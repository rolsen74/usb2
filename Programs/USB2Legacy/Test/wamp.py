# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Wireless USB remote-pipe framing, notifications and result boundaries."""

import os
from pathlib import Path
import subprocess
import tempfile


source = (Path(__file__).resolve().parents[1] / "src/WireAdapterTransfer.c").read_text()
matching = (Path(__file__).resolve().parents[1] / "src/Match.c").read_text()


def section(signature, text=source):
    start = text.index(signature)
    return text[start:text.index("\n// --", start)]


host = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
#define TRUE 1
#define FALSE 0
#define EPADR_Dir_In 0x80
#define USBCLASS_Miscellaneous 0xef
#define USBCLASS_Wireless_Controller 0xe0
#define USBCLASS_Vendor_Specific 0xff
#define WAMP_RPIPE_ABORT 14
#define TEST_PIPE 0x0a34
#define REQTYPE_Read 0x80
#define REQTYPE_Device 0
#define REQTYPE_Standard 0
#define REQCODE_Get_Descriptor 6
#define DSCTYPE_Device 1
#define DSCTYPE_Configuration 2
#define DSCTYPE_Interface 4
#define DSCTYPE_EndPoint 5
#define MIN(a,b) ((a) < (b) ? (a) : (b))
struct USB2_Register;
struct USB2_EPResource { U32 EndPointMax; };
static U32 WAMP_Word(const U8 *p) { return p[0] | (U32)p[1] << 8; }
"""

transport = r"""
static struct USB2_EPResource in, out, notify = {64};
static const U8 control[] = {0x80, 6, 0, 1, 0, 0, 16, 0};
static U32 mode, segment, step, aborts;
static U64 Now(void) { return 100; }
static S32 WAMP_PipeControl(struct USB2_Register *reg, U16 pipe, U8 request, U16 value)
{
    assert(!reg && pipe == TEST_PIPE && request == WAMP_RPIPE_ABORT && !value);
    aborts++;
    return TRUE;
}

static U32 probeRequests, probeShort;
static S32 ProbeIO(struct WAMPTransfer *transfer, struct USB2_EPResource *resource,
                  U8 *data, U32 size, S32 read)
{
    static const U8 device[18] = {18,1,0,2,0,0,0,64,0x45,0x23,0x67,0x89,0,0,0,0,0,1};
    static const U8 config[18] = {9,2,18,0,1,1,0,0x80,50, 9,4,0,0,0,3,0,0,0};
    U32 length = probeRequests == 2 ? 9 : 18;

    if (!step) {
        probeRequests++;
        length = probeRequests == 2 ? 9 : 18;
        assert(resource == &out && !read && size == 24);
        assert(LongWord(data + 4) == 100U + probeRequests);
        assert(LongWord(data + 8) == length && data[12] == 0x80);
        assert(data[16] == 0x80 && data[17] == 6 && !data[18]);
        assert(data[19] == (probeRequests == 1 ? 1 : 2) && !data[20] && !data[21]);
        assert(data[22] == length && !data[23]);
        step++;
        return size;
    }
    assert(read);
    if (step == 1) {
        assert(resource == &notify && size == 64);
        memcpy(data, (const U8[]){4, 0x93, 2, 0}, 4);
        step++;
        return 4;
    }
    assert(resource == &in);
    if (step == 2) {
        assert(size == 16);
        memset(data, 0, size);
        data[0] = 16;
        data[1] = 0x83;
        PutLongWord(data + 2, transfer->ID);
        PutLongWord(data + 6, length - probeShort);
        data[10] = 0x80;
        step++;
        return size;
    }
    assert(size == length - probeShort);
    memcpy(data, probeRequests == 1 ? device : config, size);
    step = 0;
    return size;
}

static S32 TransferIO(struct WAMPTransfer *transfer, struct USB2_EPResource *resource,
    U8 *data, U32 size, S32 read)
{
    U32 amount = mode ? 8 : segment ? 7 : 8;

    if (mode == 6) {
        assert(resource == &out && !read);
        if (!step++) {
            assert(size == 16 && data[1] == 0x81);
            return size;
        }
        assert(size == 8);
        return -1;
    }
    if (mode == 5)
        return ProbeIO(transfer, resource, data, size, read);
    if (resource == &out) {
        assert(!read);
        if (!step) {
            assert(size == (mode ? 24U : 16U));
            assert(data[0] == size && data[1] == (mode ? 0x80 : 0x81));
            assert(data[2] == 0x34 && data[3] == 0x0a);
            assert(LongWord(data + 4) == transfer->ID);
            assert(LongWord(data + 8) == amount);
            assert(data[12] == (segment ? 0x81 : 0));
            assert(data[13] == !!mode && !data[14] && !data[15]);
            if (mode)
                assert(!memcmp(data + 16, control, sizeof(control)));
        } else {
            assert(!mode && step == 1 && size == amount && data[0] == 0xaa);
        }
        step++;
        return size;
    }
    assert(read);
    if (resource == &notify) {
        assert(size == 64 && step == (mode ? 1U : 2U));
        step++;
        memcpy(data, (const U8[]){3, 0x92, 1, 4, 0x93, 2, 0}, 7);
        if (mode == 3)
            data[0] = 9;
        return 7;
    }
    assert(resource == &in);
    if (step == (mode ? 2U : 3U)) {
        assert(size == 16);
        memset(data, 0, size);
        data[0] = 16;
        data[1] = 0x83;
        PutLongWord(data + 2, transfer->ID + (mode == 2));
        PutLongWord(data + 6, mode ? 3 : amount);
        data[10] = segment ? 0x81 : 0;
        if (mode == 4)
            data[11] = 0x88;
        if (!mode) {
            data[11] = 0x47;
            step = 0;
            segment++;
        } else {
            step++;
        }
    } else {
        assert((mode == 1 || mode == 4) && step == 3 && size == 3);
        step++;
        memcpy(data, "abc", 3);
    }
    return size;
}
"""

checks = r"""
int main(void)
{
    struct WAMPTransfer transfer = {
        .Input = &in, .Output = &out, .Notify = &notify,
        .ID = 0xcafebeef, .ReadEndpoint = 0x82,
    };
    U8 interface[] = {9, 4, 0, 0, 3, 0xe0, 2, 1, 0};
    U8 data[16];

    assert(!MatchInterface(interface, 0xef, 2, 2, FALSE));
    assert(MatchInterface(interface, 0xef, 2, 2, TRUE));
    interface[7] = 2;
    assert(MatchInterface(interface, 0xef, 2, 2, FALSE));
    interface[7] = 3;
    assert(!MatchInterface(interface, 0xef, 2, 2, TRUE));

    memset(data, 0xaa, sizeof(data));
    assert(TransferSegments(&transfer, TEST_PIPE, NULL, data, 15, 8, FALSE) == 15);
    assert(segment == 2 && !step && !transfer.Available);

    segment = 0;
    mode = 1;
    assert(TransferSegments(&transfer, TEST_PIPE, control, data, 16, 8, TRUE) == 3);
    assert(!memcmp(data, "abc", 3) && step == 4 && !transfer.Available);

    step = 0;
    mode = 2;
    assert(TransferSegments(&transfer, TEST_PIPE, control, data, 16, 8, TRUE) == -1);
    assert(step == 3 && !transfer.Available);
    assert(!RecoverTransfer(&transfer, TEST_PIPE, TRUE));
    assert(aborts == 1 && step == 3);

    step = 0;
    mode = 3;
    assert(TransferSegments(&transfer, TEST_PIPE, control, data, 16, 8, TRUE) == -1);
    assert(step == 2 && !transfer.Available);

    mode = 4;
    step = 1;
    assert(RecoverTransfer(&transfer, TEST_PIPE, TRUE));
    assert(aborts == 2 && step == 4 && !transfer.ResultPending && !transfer.Available);
    assert(transfer.Deadline == 1000100 && !memcmp(data, "abc", 3));
    mode = 6;
    step = 0;
    segment = 0;
    assert(TransferSegments(&transfer, TEST_PIPE, NULL, data, 8, 8, FALSE) < 0);
    assert(step == 2 && transfer.ResultPending && transfer.SegmentSize == 8);
    mode = 4;
    step = 1;
    assert(RecoverTransfer(&transfer, TEST_PIPE, FALSE) && !transfer.ResultPending);

    mode = 5;
    step = 0;
    transfer.ID = 0;
    assert(ProbeDevice(&transfer, TEST_PIPE, 64) && probeRequests == 3 && !step);
    transfer.ID = 0;
    probeRequests = 0;
    probeShort = 1;
    assert(!ProbeDevice(&transfer, TEST_PIPE, 64) && probeRequests == 1 && !step);

    U8 config[] = {
        9, 2, 34, 0, 1, 1, 0, 0x80, 50,
        9, 4, 0, 0, 0, 3, 0, 0, 0,
        9, 4, 0, 1, 1, 3, 0, 0, 0,
        7, 5, 0x81, 3, 16, 0, 4
    };
    assert(ShowConfiguration(config, sizeof(config)));
    assert(!ShowConfiguration(config, sizeof(config) - 1));
    config[22] = 2;
    assert(!ShowConfiguration(config, sizeof(config)));
    config[22] = 1;
    config[4] = 2;
    assert(!ShowConfiguration(config, sizeof(config)));
    return 0;
}
"""

definitions = [line for line in source.splitlines() if line.startswith("#define WAMP_")]
with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    c_file = directory / "wamp.c"
    binary = directory / "wamp"
    c_file.write_text("\n".join([
        host, *definitions, section("struct WAMPTransfer\n"),
        section("static U32\nLongWord("), section("static void\nPutLongWord("),
        transport, section("static S32\nWaitResult("), section("static S32\nReadResult("),
        section("static S32\nRecoverTransfer("), section("static S32\nTransferSegments("),
        section("static S32\nMatchInterface(", matching),
        section("static S32\nExecute("), section("static S32\nReadDescriptor("),
        section("static S32\nShowConfiguration("), section("static S32\nProbeDevice("),
        checks,
    ]))
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(c_file), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
    print("Wire Adapter matching, segmentation, short reads and abort recovery passed.")
