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

static S32 TransferIO(struct WAMPTransfer *transfer, struct USB2_EPResource *resource,
    U8 *data, U32 size, S32 read)
{
    U32 amount = mode ? 8 : segment ? 7 : 8;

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
        checks,
    ]))
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(c_file), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
    print("Wire Adapter matching, segmentation, short reads and abort recovery passed.")
