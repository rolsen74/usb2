# SPDX-License-Identifier: GPL-3.0-or-later
"""Check drain barriers and end-of-job results with synthetic USB completion."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]

STUBS = r"""
#include <assert.h>
#include <stddef.h>

typedef void *PTR;
typedef int S32;
#define TRUE 1
#define FALSE 0
#define IOPARF_ABORT 1
#define IOERR_ABORTED -2
#define ParErr_LineErr 6

struct IOStdReq { int io_Command, io_Flags, io_Length, io_Error; PTR io_Data; };
struct PrinterUnit;
struct Port { void (*FinishJob)(PTR); };
struct PrinterUnit {
    struct IOStdReq *unit_JobCommand;
    PTR unit_Buffer_Active, unit_Dot4_Request, unit_ReadRequest, unit_PortUnit;
    struct Port *unit_PortInterface;
    int unit_JobError, unit_JobCancelled, unit_NoFormFeed, unit_Dot4_Active;
    int unit_JobHasData, unit_LastByteSend, unit_USB_IOReq_ActiveCount;
    int unit_PAR_IOReq_WaitingCount, unit_Buffer_WaitingCount;
    int unit_IdleTimer, unit_CloseTimer, unit_CloseAborting, unit_UnitNr, unit_PRT_Begin_MsgPortBit;
};

static int writes, feeds, replies, closes, reads, resets;
static void Printer_TimerStop(int *timer) {}
static void Buffer_Flush(struct PrinterUnit *unit) {
    unit->unit_Buffer_Active = NULL;
    unit->unit_Buffer_WaitingCount++;
}
static void Buffer_Schedule(struct PrinterUnit *unit) {
    unit->unit_Buffer_WaitingCount--;
    unit->unit_USB_IOReq_ActiveCount++;
    writes++;
}
static void Discard_Job(struct PrinterUnit *unit) {
    unit->unit_Buffer_WaitingCount = 0;
    unit->unit_PAR_IOReq_WaitingCount = 0;
}
static S32 Send_FormFeed(struct PrinterUnit *unit) {
    unit->unit_LastByteSend = '\f';
    unit->unit_USB_IOReq_ActiveCount++;
    feeds++;
    return 1;
}
static void Printer_Reply(struct PrinterUnit *unit, struct IOStdReq *io) {
    if (io->io_Flags & IOPARF_ABORT)
        io->io_Error = IOERR_ABORTED;
    replies++;
}
static void Printer_Read(struct PrinterUnit *unit, struct IOStdReq *io) { reads++; }
static void Printer_Reset(struct PrinterUnit *unit, struct IOStdReq *io) { resets++; }
static void FinishClose(PTR unit) { closes++; }
static PTR FindTask(PTR name) { return NULL; }
static void Signal(PTR task, int mask) {}
#define DebugPrintF(...)
"""

TESTS = r"""
int main(void)
{
    struct Port port = {FinishClose};
    struct IOStdReq command = {.io_Command = USB2PRINTER_CMD_DRAIN};
    struct PrinterUnit unit = {.unit_JobCommand = &command, .unit_Buffer_Active = &unit,
        .unit_JobHasData = 1, .unit_LastByteSend = 'x', .unit_PortInterface = &port};

    Finish_Job(&unit, 0);
    assert(writes == 1 && replies == 0 && feeds == 0);
    unit.unit_USB_IOReq_ActiveCount--;
    unit.unit_JobError = ParErr_LineErr;
    Finish_Job(&unit, 0);
    assert(replies == 1 && command.io_Error == ParErr_LineErr && unit.unit_JobError == ParErr_LineErr);

    unit.unit_JobCommand = &command;
    command.io_Length = 1;
    Finish_Job(&unit, 0);
    assert(replies == 2 && !feeds && !unit.unit_JobError);

    unit.unit_JobCommand = &command;
    unit.unit_JobHasData = 1;
    Finish_Job(&unit, 0);
    assert(feeds == 1 && replies == 2);
    unit.unit_USB_IOReq_ActiveCount--;
    Finish_Job(&unit, 0);
    assert(replies == 3 && !command.io_Error && !unit.unit_JobHasData);

    unit.unit_JobCommand = &command;
    unit.unit_JobHasData = 1;
    unit.unit_LastByteSend = 'x';
    unit.unit_JobCancelled = 1;
    Finish_Job(&unit, 0);
    assert(feeds == 1 && replies == 4 && command.io_Error == IOERR_ABORTED);

    unit.unit_JobCommand = &command;
    unit.unit_USB_IOReq_ActiveCount = 1;
    command.io_Command = USB2PRINTER_CMD_READ_BACK;
    Finish_Job(&unit, 0);
    assert(reads == 0);
    unit.unit_USB_IOReq_ActiveCount--;
    Finish_Job(&unit, 0);
    assert(reads == 1);

    unit.unit_JobCommand = &command;
    command.io_Command = USB2PRINTER_CMD_SOFT_RESET;
    command.io_Flags = IOPARF_ABORT;
    Finish_Job(&unit, 0);
    assert(resets == 0 && !unit.unit_JobError);
    Finish_Job(&unit, 1);
    assert(closes == 1);
}
"""


def main():
    source = (ROOT / "src/Process_Main_Shutdown.c").read_text()
    source = source[source.index("static void\nFinish_Job("):]
    commands = (ROOT.parents[1] / "inc_Public/devices/usb2printer.h").read_text()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        harness = tmp / "printer.c"
        harness.write_text(STUBS + commands + source + TESTS)
        binary = tmp / "printer"
        subprocess.run(
            [os.environ.get("CC", "cc"), "-std=c99", str(harness), "-o", str(binary)], check=True,
        )
        subprocess.run([str(binary)], check=True)
    print("Printer drain and job completion checks passed.")


if __name__ == "__main__":
    main()
