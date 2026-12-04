# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Bulk Display descriptors, notification handling, and write boundaries."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / "Programs" / "USB2Legacy" / "src"


def section(file, signature):
    source = (SRC / file).read_text()
    start = source.index(signature)
    return source[start:source.index("\n// --", start)]


stubs = r"""
#include <assert.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
#define TRUE 1
#define FALSE 0
#define DSCTYPE_Interface 4
#define USBCLASS_Bulk_Display 0x13
#define EPADR_Dir_In 0x80
#define EPATT_Type_Bulk 2
#define EPATT_Type_Interrupt 3
#define USBSPEED_Full 1
#define USBSPEED_High 2
#define USBSPEED_Super 3
#define USB2Err_Device_Detached (-30)
#define SIGBREAKF_CTRL_C (1U << 12)
#define LEGACY_TIMEOUT 2000000U

struct USB2_Register { U8 unused; };
struct USB2_IORequest { S32 io_Error; U8 io_AddZeroPackets; };
struct USB2_EPResource {
    U32 EndPointMax;
    struct USB2_IORequest *IORequests[1];
};
static U32 writes[4], terminal[4], write_count, cancel_after;
static U64 now = 100;
static U64 BDP_Now(void) { return now++; }

static S32 CheckSignal(U32 signal)
{
    assert(signal == SIGBREAKF_CTRL_C);
    return cancel_after && write_count >= cancel_after;
}

static S32 Legacy_BulkTransfer(struct USB2_EPResource *resource, U8 *data, U32 size, S32 read)
{
    assert(write_count < 4 && data && !read);
    writes[write_count] = size;
    terminal[write_count++] = resource->IORequests[0]->io_AddZeroPackets;
    return size;
}
"""

notices = r"""
#define BDP_HEADER 4U
#define BDP_IMMEDIATE 1U
static U32 reads;
static S32 tail_status = 8;

static S32 ReadInterrupt(struct USB2_EPResource *endpoint, U8 *data, U32 size, U64 deadline)
{
    assert(endpoint && deadline > now);
    if (!reads++) {
        assert(size == 64);
        memset(data, 0, size);
        data[0] = BDP_EVENT;
        data[1] = 72;
        return size;
    }
    assert(size == 8);
    memset(data, 0x41, size);
    return tail_status;
}

static struct BDPNotice queued[4];
static S32 notice_status[4];
static U32 notice_index, dispatch_count, fetched[4];

static S32 BDP_ReadNotice(struct USB2_EPResource *endpoint, const struct BDPMap *map,
    struct BDPNotice *notice, U64 deadline, U32 idle)
{
    assert(endpoint && map && deadline > now);
    assert(idle == 0 || idle == BDP_QUEUE_IDLE);
    assert(notice_index < 4);
    *notice = queued[notice_index];
    return notice_status[notice_index++];
}

static S32 BDP_DispatchNotice(struct USB2_Register *reg, U16 number,
    const struct BDPMap *map, const struct BDPNotice *notice, U64 deadline)
{
    assert(reg && map && number == 3 && deadline > now && dispatch_count < 4);
    fetched[dispatch_count++] = notice->PendingLength ? notice->Sink : BDP_SINK_SLOTS;
    return TRUE;
}
"""

header = (SRC / "BulkDisplay.h").read_text()
constants = header[header.index("#define BDP_PACKET_SIZE"):header.index("U64 BDP_Now")]
production = [
    section("BulkDisplayTransfer.c", "#define BDP_SET_TIME_SYNC"),
    notices,
    section("BulkDisplayTransfer.c", "static S32\nReceiveResponse("),
    section("BulkDisplay.c", "S32\nBDP_ReadNotice(").replace("BDP_ReadNotice(", "ReadWireNotice("),
    section("BulkDisplayTransfer.c", "static S32\nWritePart("),
    section("BulkDisplaySession.c", "#define BDP_SCRIPT_LINE"),
    section("BulkDisplaySession.c", "static S32\nSplitLine("),
]

checks = r"""
int main(void)
{
    U8 hs[] = {7, 5, 1, 2, 0, 2, 0};
    U8 ss[] = {7, 5, 1, 2, 0, 4, 0, 6, 0x30, 15, 0, 0, 0};
    U8 notice[] = {7, 5, 0x81, 3, 64, 0, 1, 6, 0x30, 0, 0, 64, 0};
    U8 iface[] = {9, 4, 0, 0, 3, 0x13, 0, 0, 0};
    U8 data[131072] = {0};
    struct USB2_IORequest io = {0};
    struct USB2_EPResource endpoint = {512, {&io}};
    struct USB2_Register reg;
    struct BDPMap map = {0};
    struct BDPNotice event;
    char line[] = "primary 2 \"Work:Test Data/header\" payload # comment";
    char invalid[] = "primary \"unfinished";
    char *args[4];

    assert(USB2_BDPInterface(iface, sizeof(iface)));
    iface[7] = 2;
    assert(!USB2_BDPInterface(iface, sizeof(iface)));
    assert(USB2_BDPEndpoint(hs, sizeof(hs), USBSPEED_High));
    assert(!USB2_BDPEndpoint(hs, sizeof(hs), USBSPEED_Full));
    hs[6] = 1;
    assert(!USB2_BDPEndpoint(hs, sizeof(hs), USBSPEED_High));
    assert(USB2_BDPEndpoint(ss, sizeof(ss), USBSPEED_Super));
    assert(!USB2_BDPEndpoint(ss, 12, USBSPEED_Super));
    ss[9] = 1;
    assert(!USB2_BDPEndpoint(ss, sizeof(ss), USBSPEED_Super));
    assert(USB2_BDPEndpoint(notice, sizeof(notice), USBSPEED_Super));
    assert(!USB2_BDPEndpoint(notice, 7, USBSPEED_Super));
    notice[11] = 65;
    assert(!USB2_BDPEndpoint(notice, sizeof(notice), USBSPEED_Super));

    assert(ReadWireNotice(&endpoint, &map, &event, now + 200, 50) == TRUE);
    assert(event.Type == BDP_EVENT && event.InlineLength == 68 && event.Bytes[67] == 0x41);
    reads = 0;
    tail_status = BDP_CANCELLED;
    assert(ReadWireNotice(&endpoint, &map, &event, now + 200, 50) == BDP_CANCELLED);

    queued[0] = (struct BDPNotice){.Type = BDP_RESPONSE_READY, .Sink = 4, .PendingLength = 100};
    queued[1] = (struct BDPNotice){.Type = BDP_EVENT};
    queued[2] = (struct BDPNotice){.Type = BDP_RESPONSE_READY, .Sink = 2, .PendingLength = 70};
    notice_status[0] = notice_status[1] = notice_status[2] = TRUE;
    assert(ReceiveResponse(&reg, &endpoint, &map, 3, 2, FALSE) == TRUE);
    assert(dispatch_count == 3 && fetched[0] == 4 && fetched[1] == BDP_SINK_SLOTS && fetched[2] == 2);
    notice_index = 0;
    notice_status[1] = BDP_IDLE;
    assert(ReceiveResponse(&reg, &endpoint, &map, 3, 2, TRUE) == TRUE);
    notice_index = 0;
    notice_status[0] = BDP_CANCELLED;
    assert(ReceiveResponse(&reg, &endpoint, &map, 3, 2, TRUE) == BDP_CANCELLED);

    assert(WritePart(&endpoint, data, sizeof(data), "payload") == TRUE);
    assert(write_count == 2 && writes[0] == 65536 && writes[1] == 65536 && !terminal[0] && terminal[1]);
    write_count = 0;
    cancel_after = 1;
    assert(WritePart(&endpoint, data, sizeof(data), "payload") == BDP_CANCELLED && write_count == 1);

    assert(SplitLine(line, args) == 4 && !strcmp(args[2], "Work:Test Data/header"));
    assert(SplitLine(invalid, args) < 0);
    puts("Bulk Display descriptor, FIFO, cancellation and packet-boundary fixtures passed.");
    return 0;
}
"""

with tempfile.TemporaryDirectory() as directory:
    build = Path(directory)
    source = build / "bdp.c"
    binary = build / "bdp"
    source.write_text("\n".join([stubs, '#include "USB2BulkDisplay.h"', constants, *production, checks]))
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
         "-I", str(ROOT / "inc_Private"), str(source), "-o", str(binary)],
        check=True,
    )
    subprocess.run([str(binary)], check=True)
