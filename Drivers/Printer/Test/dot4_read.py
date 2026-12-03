# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the actual DOT4 state machine with fake USB completions."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]

STUBS = r"""
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef void *PTR;
typedef uint8_t U8;
typedef int8_t S8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef int32_t S32;
typedef uint32_t ULONG;
#define TRUE 1
#define FALSE 0
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define LE_SWAP16(a) (a)
#define CMD_READ 2
#define CMD_WRITE 3
#define IOPARF_ABORT 1
#define USB2Err_Device_Detached -10
#define USB2Err_Host_Timeout -11
#define IOERR_NOCMD -3
#define ParErr_NotOpen 5
#define ParErr_LineErr 6
#define REQTYPE_Write 0
#define REQTYPE_Standard 0
#define REQTYPE_Class 32
#define REQTYPE_Interface 1
#define REQTYPE_EndPoint 2
#define REQCODE_Clear_Feature 1
#define USBFEATURE_EndPoint_Halt 0

struct IOStdReq { U32 io_Flags, io_Actual, io_Length, io_Command; PTR io_Data; S32 io_Error; };
struct USB2_IORequest { U32 io_Command, io_Length, io_Actual, io_TimeOut, io_AllowShortPackets;
    PTR io_Data; S32 io_Error; };
struct USB2_SetupData { U8 RequestType, RequestCode; U16 Length, Value, Index; };
struct USB2_EPResource { struct USB2_IORequest *IORequests[1]; struct USB2_SetupData *SetupData; U32 EndPointMax; };
struct USB2_Register { struct USB2_EPResource *Res_Control; };
struct USB2_Interface { U32 IFC_Num; };
struct TimeVal { U32 Seconds, Microseconds; };
struct TimerIFace { void (*GetUpTime)(struct TimeVal *); };
static U32 now;
static struct USB2_IORequest *active;
static U32 replies;

static void clock_read(struct TimeVal *time) { time->Seconds = 0; time->Microseconds = now; }
static void SendIO(struct USB2_IORequest *io) { assert(!active); active = io; }
static void AbortIO(PTR io) {}
static void WaitIO(PTR io) {}
static PTR RemHead(PTR list) { return NULL; }
static PTR FindTask(PTR name) { return NULL; }
static void Signal(PTR task, U32 bits) {}
#define WaitPort(a) ((void) 0)
"""

HELPERS = r"""
static void Printer_Reply(struct PrinterUnit *unit, struct IOStdReq *request) { replies++; }
static void Printer_TimerArm(struct PrinterTimer *timer, U32 usec) { timer->Pending = 1; }
static void Printer_TimerStop(struct PrinterTimer *timer) { timer->Pending = 0; }
"""

TESTS = r"""
static void receive(struct PrinterUnit *unit, const U8 *data, U32 size, S32 error)
{
    struct USB2_IORequest *io = active;

    assert(io && io->io_Command == CMD_READ);
    assert(size <= io->io_Length);
    if (size)
        memcpy(io->io_Data, data, size);
    io->io_Error = error;
    io->io_Actual = size;
    active = NULL;
    Dot4_Complete(unit, io);
    Dot4_Schedule(unit);
}

static void grant(struct PrinterUnit *unit)
{
    struct USB2_IORequest *io = active;

    assert(io && io->io_Command == CMD_WRITE);
    assert(io->io_Length == 11);
    assert(((const U8 *) io->io_Data)[6] == DOT4_CMD_CREDIT_CHANNEL);
    active = NULL;
    io->io_Actual = io->io_Length;
    Dot4_Complete(unit, io);
    Dot4_Schedule(unit);
}

int main(void)
{
    struct USB2_IORequest tx = {0};
    struct USB2_IORequest rx = {0};
    struct USB2_EPResource out = {{&tx}, NULL, 64};
    struct USB2_EPResource in = {{&rx}, NULL, 64};
    struct TimerIFace clock = {clock_read};
    struct PrinterUnit unit = {0};
    struct IOStdReq request = {0};
    U8 buffer[8];
    const U8 ack[] = {0, 0, 0, 10, 1, 0, 0x83, 0, 5, 5};
    const U8 packet[] = {5, 5, 0, 9, 2, 0, 'a', 'b', 'c'};

    unit.unit_Dot4_Clock = &clock;
    unit.unit_Bulk_Tx_Resource = &out;
    unit.unit_Bulk_Rx_Resource = &in;
    unit.unit_Dot4_Ready = 1;
    unit.unit_Dot4_ChannelOpen = 1;
    unit.unit_Dot4_Socket = 5;
    unit.unit_Dot4_ReadMaximum = 64;
    request.io_Command = USB2PRINTER_CMD_READ_BACK;
    request.io_Data = buffer;
    request.io_Length = 2;

    Dot4_Packet(&unit, (U8 *) packet, sizeof(packet));
    assert(!unit.unit_Dot4_ReadUsed && !unit.unit_Dot4_Credits);

    unit.unit_Dot4_Request = &request;
    Dot4_Schedule(&unit);
    grant(&unit);
    receive(&unit, packet, sizeof(packet), 0);
    receive(&unit, ack, sizeof(ack), 0);
    assert(!active && replies == 1 && request.io_Actual == 2 && !memcmp(buffer, "ab", 2));
    assert(!unit.unit_Dot4_ReadCredit && unit.unit_Dot4_Credits == 2);

    unit.unit_Dot4_Request = &request;
    Dot4_Schedule(&unit);
    assert(!active && replies == 2 && request.io_Actual == 1 && buffer[0] == 'c');

    request.io_Actual = 0;
    unit.unit_Dot4_Request = &request;
    Dot4_Schedule(&unit);
    grant(&unit);
    receive(&unit, ack, sizeof(ack), 0);
    receive(&unit, NULL, 0, 0);
    assert(active && !request.io_Actual);
    now = DOT4_EXCHANGE_US;
    receive(&unit, NULL, 0, USB2Err_Host_Timeout);
    assert(!active && replies == 3 && !request.io_Actual && !request.io_Error && unit.unit_Dot4_ReadCredit);

    unit.unit_Dot4_Request = &request;
    Dot4_Schedule(&unit);
    receive(&unit, packet, sizeof(packet), 0);
    assert(!active && replies == 4 && request.io_Actual == 2);

    unit.unit_Dot4_ReadMaximum = 0;
    unit.unit_Dot4_Request = &request;
    Dot4_Schedule(&unit);
    assert(!active && replies == 5 && request.io_Error == IOERR_NOCMD);
}
"""


def main():
    source = ROOT / "src"
    layout = (source / "All.h").read_text()
    layout = layout[layout.index("#define NR_of_TXs"):layout.index("extern struct Interface")]
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        definitions = (ROOT / "inc/Printer.h").read_text()
        commands = (ROOT.parents[1] / "inc_Public/devices/usb2printer.h").read_text()
        (tmp / "All.h").write_text(STUBS + definitions + commands + layout + HELPERS)
        harness = tmp / "dot4.c"
        harness.write_text((source / "Dot4.c").read_text() + TESTS)
        binary = tmp / "dot4"
        subprocess.run(
            [os.environ.get("CC", "cc"), "-std=c99", str(harness), "-o", str(binary)], check=True,
        )
        subprocess.run([str(binary)], check=True)
    print("DOT4 reverse flow control checks passed.")


if __name__ == "__main__":
    main()
