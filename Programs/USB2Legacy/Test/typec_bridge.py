# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise Bridge descriptor validation and PPM reply dispatch with scripted USB reads."""

import os
from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[3]
src = root / "Programs" / "USB2Legacy" / "src"
watch = (src / "TypeCBridgeWatch.c").read_text()


def section(start):
    offset = watch.index(start)
    return watch[offset:watch.index("\n// --", offset)]


definitions = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef int32_t S32;
#define TRUE 1
#define FALSE 0
#define USBSPEED_Full 1
#define USBSPEED_High 2
#define DSCTYPE_Configuration 2
#define DSCTYPE_Interface 4
#define DSCTYPE_EndPoint 5
#define DSCTYPE_Other_Speed_Configuration 7
#define DSCTYPE_Interface_Association 11
#define USBCLASS_TypeC_Bridge 0x12
#define EPADR_Dir_In 0x80
#define EPATT_Type_Interrupt 3
#define CMD_READ 2
struct USB2_IORequest {
    U32 io_Command, io_Length, io_TimeOut, io_AllowShortPackets, io_Actual;
    U8 *io_Data;
};
struct USB2_EPResource { struct USB2_IORequest *IORequests[1]; };
"""

mock = r"""
struct packet { U8 status, connector, length, type; };
static struct packet packets[8];
static U32 pos, total, sends, refuse;
static U8 sent[8], parameters[8];

static S32 KeepWaiting(struct BridgeWatch *session) { return !session->Detached; }
static S32 USB2_EPRes_Destall(struct USB2_EPResource *resource) { return resource != NULL; }
static S32 BillboardChange(struct BridgeWatch *session) { return !session->Detached; }

static S32 WatchIO(struct BridgeWatch *session, struct USB2_EPResource *input,
    enum WatchPhase phase, S32 enabling)
{
    struct USB2_IORequest *io = input->IORequests[0];
    const struct packet *packet;

    assert(input == session->Input && phase == session->Phase && !enabling);
    if (pos == total)
        return FALSE;
    packet = &packets[pos++];
    memset(io->io_Data, 0, io->io_Length);
    io->io_Data[0] = packet->type ? packet->type : BRIDGE_NOTIFY_PPM;
    io->io_Data[4] = packet->connector << 1;
    io->io_Data[5] = packet->length;
    io->io_Data[7] = packet->status;
    io->io_Actual = packet->type ? 4 : 8 + packet->length;
    return TRUE;
}

static S32 WatchSend(struct BridgeWatch *session, U8 code, U32 parameter, enum WatchPhase phase)
{
    if (refuse)
        return FALSE;
    session->Phase = phase;
    sent[sends] = code;
    parameters[sends++] = parameter;
    return TRUE;
}
"""

tests = r"""
int main(void)
{
    U8 descriptor[] = {
        9, 4, 2, 0, 1, 0x12, 0, 0, 0,
        7, 0x21, 0, 1, 0x0a, 0, 9,
        7, 5, 0x83, 3, 64, 0, 4, 0, 0
    };
    U8 endpoint;
    U8 reply[64];
    struct USB2_IORequest io = {0};
    struct USB2_EPResource input = {{&io}};
    struct BridgeWatch session = {.Input = &input, .Connectors = 0x0a};

    assert(!USB2_BridgeValidate(descriptor, 23, USBSPEED_Full, &endpoint));
    assert(endpoint == 0x83);
    assert(USB2_BridgeValidate(descriptor, 24, USBSPEED_High, &endpoint));
    descriptor[16] = 9;
    assert(!USB2_BridgeValidate(descriptor, 25, USBSPEED_High, &endpoint));
    descriptor[18] = 3;
    assert(USB2_BridgeValidate(descriptor, 25, USBSPEED_High, &endpoint));

    assert(ValidCCI(PPM_COMPLETED | PPM_NOT_SUPPORTED, 0, 0));
    assert(!ValidCCI(PPM_COMPLETED | PPM_NOT_SUPPORTED, 0, 4));
    assert(!ValidCCI(PPM_COMPLETED | PPM_ACKNOWLEDGED, 0, 0));
    assert(ValidReply(PPM_GET_PDOS, 56, (U8[8]){[5] = 56, [7] = PPM_COMPLETED}));
    assert(!ValidReply(PPM_GET_PDOS, 56, (U8[8]){[5] = 55, [7] = PPM_COMPLETED}));

    packets[0] = (struct packet){PPM_COMPLETED, 1, 0, 0};
    packets[1] = (struct packet){PPM_ERROR, 3, 0, 0};
    packets[2] = (struct packet){PPM_RESET_COMPLETED, 0, 0, 0};
    total = 3;
    session.Phase = WATCH_RESET_REPLY;
    assert(WatchRead(&session, PPM_RESET_COMPLETED, reply));
    assert(!session.Pending && !session.ErrorEvents && !sends);

    packets[3] = (struct packet){PPM_COMPLETED, 1, 0, 0};
    packets[4] = (struct packet){PPM_COMPLETED | PPM_CANCELLED, 1, 0, 0};
    packets[5] = (struct packet){PPM_ACKNOWLEDGED, 1, 0, 0};
    total = 6;
    assert(CancelPending(&session));
    assert(sends == 2 && sent[0] == PPM_CANCEL && sent[1] == PPM_ACK);
    assert(parameters[1] == PPM_ACK_COMMAND && session.Pending == 1);

    refuse = TRUE;
    assert(!WatchAck(&session, PPM_ACK_CHANGE));
    assert(session.Pending == 1 && session.Phase == WATCH_IDLE);
    refuse = FALSE;
    assert(!WatchAck(&session, PPM_ACK_CHANGE));
    assert(session.Pending == 1 && session.Phase == WATCH_CHANGE_ACK_REPLY);
    packets[6] = (struct packet){0, 1, 0, 0};
    packets[7] = (struct packet){PPM_ACKNOWLEDGED, 1, 0, 0};
    total = 8;
    assert(ReadAck(&session));
    assert(session.Pending == 1 && session.Phase == WATCH_IDLE && !session.NextPending);

    packets[0] = (struct packet){0, 0, 0, BRIDGE_NOTIFY_BILLBOARD};
    packets[1] = (struct packet){PPM_ERROR, 0, 0, 0};
    packets[2] = (struct packet){PPM_COMPLETED | PPM_BUSY, 0, 0, 0};
    packets[3] = (struct packet){0, 2, 0, 0};
    pos = 0;
    total = 4;
    session.Pending = 0;
    assert(WatchRead(&session, PPM_COMPLETED, reply));
    assert(session.BillboardEvents == 1 && session.ErrorEvents == 1);
    assert(reply[7] == PPM_COMPLETED);
    assert(!WatchRead(&session, 0, reply));
    assert(!session.Pending);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    macros = (src / "TypeCBridge.h").read_text().splitlines()
    source = "\n".join([
        definitions,
        "\n".join(line for line in macros if line.startswith(("#define PPM_", "#define BRIDGE_"))),
        "#define PPM_ACK_CHANGE 1U",
        "#define PPM_ACK_COMMAND 2U",
        "#define BRIDGE_NOTIFY_BILLBOARD 0x03",
        '#include "USB2TypeCBridge.h"',
        section("enum WatchPhase"),
        mock,
        *(section("static S32\n" + name + "(") for name in (
            "ValidCCI", "WatchRead", "ReadAck", "WatchAck", "ValidReply", "CancelPending",
        )),
        tests,
    ])
    (directory / "typec.c").write_text(source)
    binary = directory / "typec"
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
        "-I", str(root / "inc_Private"), str(directory / "typec.c"), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
