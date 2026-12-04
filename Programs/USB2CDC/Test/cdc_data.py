# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the CDC Data framing, NTB layout and RNDIS exchange logic on the host."""

import os
from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[3]
legacy = root / "Drivers" / "CDCControl"
network = root / "Drivers" / "Ethernet" / "CDC_ECM"


def section(path, signature):
    source = path.read_text()
    offset = source.index(signature)
    return source[offset:source.index("\n// --", offset)]


definitions = r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
#define TRUE 1
#define FALSE 0
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define CDC_ATM_CELL_SIZE 53
#define USB2_ISO_PACKET_ERROR 0xffff
#define USB2_CDC_WRAPPER_HEADER_SIZE 4
#define USB2_CDC_OK 0
#define USB2_CDC_SHORT_BUFFER 6
#define USB2_CDC_IO_ERROR 4
struct CDCInterface { int ignored; };
struct CDCChannel {
    U16 WrapperSize;
    U8 WrapperHeader[USB2_CDC_WRAPPER_HEADER_SIZE];
    U8 ISDNWrapperFault;
};
struct CDCRequest { U8 *Data; U32 Length, Actual; };
static U8 wire[] = {7, 0, 0x51, 0xfd, 1, 2, 3, 5, 0, 0x91, 0x51, 9};
static size_t read_pos;
static size_t read_limit = sizeof(wire);

static S32 CDC_ReadBytes(struct CDCInterface *cdc, struct CDCChannel *channel,
    U8 *data, U32 count, S32 *reset, S32 wait, struct CDCRequest *request)
{
    assert(cdc && channel && request && !wait);
    *reset = count > read_limit - read_pos;
    if (*reset)
        return FALSE;
    memcpy(data, wire + read_pos, count);
    read_pos += count;
    return TRUE;
}

static void CopyMem(const void *src, void *dst, size_t count) { memcpy(dst, src, count); }
static struct { void (*CopyMem)(const void *, void *, size_t); } exec = {CopyMem}, *IExec = &exec;

#define NCM_FORMAT_16 0
#define NCM_FORMAT_32 1
#define NCM_FORMAT_EXTENDED 2
#define NCM_NTH16_SIZE 12
#define NCM_NTH32_SIZE 16
#define NCM_NTHX_SIZE 16
#define NCM_NDP16_SIZE 16
#define NCM_NDP32_SIZE 32
#define NCM_NDPX_SIZE 44
static U32 NCM_WorstFrameOffset(U32 divisor, U32 remainder, U32 offset, U32 header)
{
    assert(header == 0);
    return offset + (remainder + divisor - offset % divisor) % divisor;
}

#define DSCTYPE_Interface 4
#define DSCTYPE_Interface_Association 11
#define USBCLASS_CDC_Control 2
#define DESC_CLASS_INTERFACE 0x24

#define REQTYPE_Write 0
#define REQTYPE_Class 0x20
#define REQTYPE_Interface 1
#define USB2Err_Device_Detached (-4)
struct USB2_IORequest { S32 io_Error; };
struct USB2_Interface { U16 IFC_Num; };
struct devUnit {
    void *unit_ECMNotify;
    struct USB2_Interface *unit_USBInterface;
    struct USB2_IORequest *unit_USBControlIOReq;
    U32 unit_RNDISRequest;
};
static U64 now, response_time;
static U32 command_type, request_id, polls, indications, keepalives;
static S32 expire_during_read;

static U64 Now(void) { return now; }
static void Delay(U32 ticks) { now += ticks * 20000; }

static struct { void (*Delay)(U32); } dos = {Delay}, *IDOS = &dos;

static U32 CDC_Get32(const U8 *buffer)
{
    return buffer[0] | ((U32)buffer[1] << 8) | ((U32)buffer[2] << 16) | ((U32)buffer[3] << 24);
}

static void CDC_Put32(U8 *buffer, U32 value)
{
    buffer[0] = value;
    buffer[1] = value >> 8;
    buffer[2] = value >> 16;
    buffer[3] = value >> 24;
}

static S32 Wired_ControlRequest(struct devUnit *unit, U8 type, U8 request, U16 value,
    U16 index, U8 *data, U16 length)
{
    assert(unit && type == 0x21 && !request && !value && index == 3 && length == 12);
    command_type = CDC_Get32(data);
    request_id = CDC_Get32(data + 8);
    return 0;
}

static S32 CheckNotification(struct devUnit *unit)
{
    assert(unit->unit_ECMNotify);
    return now >= response_time;
}

static U32 ReadResponse(struct devUnit *unit, U8 *response, U16 size, U32 timeout)
{
    assert(unit && size == 1024 && timeout && timeout <= 1000000);
    polls++;
    if (now < response_time)
        return 0;
    if (expire_during_read)
        now += 10000001;
    CDC_Put32(response, command_type | 0x80000000U);
    CDC_Put32(response + 8, request_id);
    return 16;
}

static void Indication(struct devUnit *unit, const U8 *response, U32 length)
{
    assert(unit && response && length);
    indications++;
}

static void KeepaliveReply(struct devUnit *unit, const U8 *response, U32 timeout)
{
    assert(unit && response && timeout);
    keepalives++;
}
"""

tests = r"""
int main(void)
{
    U8 record[128] = {0};
    U8 packet[64];
    U8 reply[1024];
    U8 input[12] = {0};
    U8 config[] = {
        8, 11, 0, 3, 2, 6, 0, 0,
        9, 4, 0, 0, 0, 2, 6, 0, 0,
        5, 0x24, 6, 0, 2,
        5, 0x24, 6, 0, 2,
        9, 4, 2, 0, 0, 0x0a, 0, 0, 0,
    };
    struct CDCATMFramer framer = {.Record = record, .Limit = sizeof(record), .Format = 2};
    struct CDCInterface cdc = {0};
    struct CDCChannel channel = {0};
    struct CDCRequest request = {.Data = reply, .Length = 6};
    struct USB2_Interface control = {3};
    struct USB2_IORequest io = {0};
    struct devUnit unit = {.unit_USBInterface = &control, .unit_USBControlIOReq = &io};
    struct NCMLayout in = {.Divisor = 4, .Alignment = 4};
    struct NCMLayout out = {.Divisor = 4, .Alignment = 4};
    U32 offset = 0;

    /* After a gap, ignore an incomplete segment. Exact-size packets need a ZLP. */
    memset(packet, 0x77, sizeof(packet));
    assert(!CDC_ATMFeed(&framer, packet, 12, 52, &offset));
    offset = 0;
    assert(!CDC_ATMFeed(&framer, packet, 52, 52, &offset));
    offset = 0;
    assert(CDC_ATMFeed(&framer, packet, 0, 52, &offset) && framer.Size == 52);
    assert(!CDC_ATMFeed(&framer, packet, USB2_ISO_PACKET_ERROR, 52, &offset));
    assert(!framer.Sync && !framer.Size);

    /* A Type 1 cell can span two records and one interval can finish multiple cells. */
    framer.Format = 1;
    framer.Limit = 53;
    offset = 0;
    assert(!CDC_ATMFeed(&framer, packet, 0, 64, &offset));
    assert(CDC_ATMFeed(&framer, packet, 64, 64, &offset) && offset == 53);
    framer.Size = 0;
    assert(!CDC_ATMFeed(&framer, packet, 64, 64, &offset) && framer.Size == 11);
    offset = 0;
    assert(CDC_ATMFeed(&framer, packet, 42, 64, &offset) && framer.Size == 53);

    assert(CDC_ReadWrapper(&cdc, &channel, &request) == USB2_CDC_SHORT_BUFFER);
    assert(request.Actual == 7 && read_pos == 4 && channel.WrapperSize == 7);
    request.Length = sizeof(reply);
    assert(CDC_ReadWrapper(&cdc, &channel, &request) == USB2_CDC_OK);
    assert(request.Actual == 7 && !memcmp(reply, wire, 7));
    read_limit = sizeof(wire) - 1;
    assert(CDC_ReadWrapper(&cdc, &channel, &request) == USB2_CDC_IO_ERROR && channel.ISDNWrapperFault);

    assert(NCM_MBIMDatagramLimit(&in, NCM_FORMAT_16, 4096, 16384) == 4096);
    assert(NCM_MBIMDatagramLimit(&out, NCM_FORMAT_16, 4096, 2048) < 2048);
    assert(NCM_MBIMDatagramLimit(&out, NCM_FORMAT_32, 1514, 2048) == 1514);

    assert(CDC_DataOwner(config, sizeof(config), 2) == config + 8);
    config[3] = 2;
    assert(!CDC_DataOwner(config, sizeof(config), 2));
    config[3] = 3;
    config[26] = 1;
    assert(!CDC_DataOwner(config, sizeof(config), 2));

    /* A device that answers after a second still initializes. */
    response_time = 1000000;
    assert(Command(&unit, input, 12, 2, reply) == 16);
    assert(now >= response_time && polls > 1 && request_id == 1);

    unit.unit_ECMNotify = &io;
    response_time = now + 11000000;
    polls = 0;
    assert(!Command(&unit, input, 12, 2, reply));
    assert(polls > 1 && now < response_time);

    response_time = now + 20000;
    expire_during_read = TRUE;
    assert(!Command(&unit, input, 12, 2, reply));
    assert(!indications && !keepalives);
    return 0;
}
"""

rndis = network / "src/RNDIS_Setup.c"
configure = network / "src/NCM_Configure.c"
with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    macros = [line for line in rndis.read_text().splitlines() if line.startswith("#define RNDIS_")]
    header = (legacy / "inc/CDC.h").read_text()
    framer = header[header.index("struct CDCATMFramer\n"):header.index("struct CDCISOStream\n")]
    code = "\n".join([
        definitions,
        *macros,
        framer,
        section(legacy / "src/ATM.c", "S32\nCDC_ATMValidFrame("),
        section(legacy / "src/ATMISO.c", "S32\nCDC_ATMFeed("),
        section(legacy / "src/ReadWrapper.c", "S32\nCDC_ReadWrapper("),
        section(configure, "struct NCMLayout\n"),
        section(configure, "static U32\nNCM_FitLayout("),
        section(configure, "static U32\nNCM_MBIMDatagramLimit("),
        section(rndis, "static U32\nCommand("),
        section(root / "Programs/USB2Analyzer/src/DescribeDescriptors.c", "static const U8 *\nCDC_DataOwner("),
        tests,
    ])
    source = directory / "cdc_data.c"
    binary = directory / "cdc_data"
    source.write_text(code)
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(source), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
    print("CDC Data framing, directional NTB capacity and RNDIS deadlines passed.")
