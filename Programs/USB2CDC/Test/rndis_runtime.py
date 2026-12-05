# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise live RNDIS control phases without a USB device."""

import os
from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[3]
driver = (root / "Drivers/Ethernet/CDC_ECM/src/RNDIS_Setup.c").read_text()
worker = (root / "Drivers/Ethernet/Common/Cable/Process_Main.c").read_text()
chip = (root / "Drivers/Ethernet/CDC_ECM/inc/WiredChip.h").read_text()


def section(signature, source=driver):
    start = source.index(signature)
    return source[start:source.index("\n// --", start)]


host = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef void *PTR;
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;

#define TRUE 1
#define FALSE 0
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define LE_SWAP16(x) (x)
#define CMD_READ 2
#define CMD_WRITE 3
#define REQTYPE_Read 128
#define REQTYPE_Write 0
#define REQTYPE_Class 32
#define REQTYPE_Interface 1
#define USB2Err_Device_Detached (-4)

struct USB2_SetupData {
    U8 RequestType, RequestCode;
    U16 Value, Index, Length;
};
struct USB2_IORequest {
    struct USB2_SetupData *io_SetupData;
    U8 *io_Data;
    U32 io_Length, io_SetupLength, io_TimeOut, io_Actual;
    U8 io_AllowShortPackets, io_Command;
    S32 io_Error;
};
struct devUnit {
    S32 unit_Configured, unit_ControlNeedsSetup, unit_NCMExternal;
    S32 unit_Running, unit_Online, unit_LinkTimerPending;
    U32 unit_BeginIOMsgPortBit;
    struct { U8 mp_SigBit; } *unit_LinkPort;
    struct { struct USB2_IORequest Request; } *unit_LinkTimer;
    struct { U32 MsgPortBit; } *unit_USBBulkIn, *unit_USBBulkOut;
    U8 unit_CDCSubclass;
    struct USB2_IORequest *unit_USBControlIOReq;
    struct { struct { struct USB2_SetupData *SetupData; U32 MsgPortBit; } *Res_Control; U32 Stack_MsgPortBit; } *unit_USBRegister;
    struct { U32 MsgPortBit; } *unit_ECMNotify;
    struct { U8 IFC_Num; } *unit_USBInterface;
    U64 unit_RNDISActivity, unit_RNDISRetry, unit_RNDISFilterRetry, unit_RNDISDeadline, unit_RNDISMediaPoll, unit_RNDISResponsePoll, unit_RNDISNotifyRetry;
    S32 unit_RNDISNotifyDisabled, unit_ECMPending;
    U32 unit_RNDISOperation, unit_RNDISPhase, unit_RNDISRequest;
    U32 unit_RNDISAppliedFilter, unit_RNDISPendingFilter;
    S32 unit_RNDISInitialized, unit_RNDISFilterSwitch, unit_Promiscuous;
    U8 unit_RNDISShorts, unit_RNDISAborting, unit_RNDISNotices, unit_RNDISControl[1024];
    S32 unit_RNDISResetPending, unit_RNDISFilterPending, unit_ECMLink;
};

static U64 now;
static S32 pending, completed, aborted, deferAbort;
static PTR workerTimer;
static U32 workerWakes;
#define SIGBREAKF_CTRL_C (1U << 12)
#define S2EVENT_OFFLINE 1

static U32 Wait(U32 mask)
{
    static const U32 wakes[] = {1, 16, 8, SIGBREAKF_CTRL_C};
    assert(workerWakes < sizeof(wakes) / sizeof(wakes[0]));
    U32 wake = wakes[workerWakes++];
    assert(mask & wake);
    return wake;
}

static U64 Now(void) { return now; }
static void SendIO(PTR io)
{
    assert(io && !pending);
    pending = TRUE;
    completed = FALSE;
}
static S32 CheckIO(PTR io)
{
    if (io == workerTimer)
        return TRUE;
    assert(io && pending);
    return completed;
}
static void WaitIO(PTR io)
{
    assert(CheckIO(io));
    if (io != workerTimer)
        pending = FALSE;
}
static void AbortIO(PTR io)
{
    assert(io && pending && !completed);
    if (!deferAbort)
        completed = TRUE;
    aborted++;
}
static struct {
    void (*SendIO)(PTR);
    S32 (*CheckIO)(PTR);
    void (*WaitIO)(PTR);
    void (*AbortIO)(PTR);
    U32 (*Wait)(U32);
} exec = { SendIO, CheckIO, WaitIO, AbortIO, Wait }, *IExec = &exec;

static U32 CDC_Get32(const U8 *p)
{
    return p[0] | (U32)p[1] << 8 | (U32)p[2] << 16 | (U32)p[3] << 24;
}
static void CDC_Put32(U8 *p, U32 value)
{
    for (U32 i = 0; i < 4; i++)
        p[i] = value >> (8 * i);
}
static U32 syncFilter, syncFailures, delayReply;
static U64 expectedDeadline;
static struct devUnit *draining;
static S32 CDC_PowerPaused(struct devUnit *unit) { (void)unit; return FALSE; }
static void Delay(U32 ticks)
{
    now += ticks * 20000;
    if (draining && pending && !completed) {
        struct USB2_IORequest *io = draining->unit_USBControlIOReq;
        if (io->io_Command == CMD_WRITE) {
            assert(draining->unit_RNDISOperation == 5 && expectedDeadline == draining->unit_RNDISDeadline);
            assert(CDC_Get32(io->io_Data + 12) == 0x0001010eU && CDC_Get32(io->io_Data + 16) == 4);
            syncFilter = CDC_Get32(io->io_Data + 28);
            io->io_Actual = io->io_Length;
        } else {
            assert(io->io_Command == CMD_READ);
            if (delayReply)
                return;
            memset(io->io_Data, 0, 28);
            CDC_Put32(io->io_Data, 0x80000000U | draining->unit_RNDISOperation);
            CDC_Put32(io->io_Data + 8, draining->unit_RNDISRequest);
            if (draining->unit_RNDISOperation == 4) {
                CDC_Put32(io->io_Data + 4, 28);
                CDC_Put32(io->io_Data + 16, 4);
                CDC_Put32(io->io_Data + 20, 16);
                io->io_Actual = 28;
            } else {
                CDC_Put32(io->io_Data + 4, 16);
                CDC_Put32(io->io_Data + 12, syncFailures ? 0xc00000bb : 0);
                io->io_Actual = 16;
            }
        }
        io->io_Error = 0;
        completed = TRUE;
    }
}
static struct { void (*Delay)(U32); } dos = {Delay}, *IDOS = &dos;
void RNDIS_Service(struct devUnit *unit, S32 notified);

"""

worker_test = "\n".join(line for line in chip.splitlines() if line.startswith((
    "#define WIRED_LINK_UNCONFIGURED", "#define WIRED_CONTROL_UNCONFIGURED",
    "#define CDC_SUBCLASS_RNDIS", "#define CDC_SUBCLASS_NCM"
))) + r"""
#define WIRED_LINK_NOTIFY_SIGNAL(unit) RNDIS_Signals(unit)
static U32 controlRuns, linkRuns, arms;
static void Wired_ArmLinkTimer(struct devUnit *unit) { assert(unit); arms++; }
static void Handle_USBFunction(struct devUnit *unit) { (void)unit; assert(0); }
static void Handle_BeginIOMessages(struct devUnit *unit) { (void)unit; assert(0); }
static void Handle_AbortIOMessages(struct devUnit *unit) { (void)unit; assert(0); }
static void Handle_BulkInMessages(struct devUnit *unit) { (void)unit; assert(0); }
static void Handle_BulkOutMessages(struct devUnit *unit) { (void)unit; assert(0); }
static void SignalSanaEvent(struct devUnit *unit, U32 event) { (void)unit; (void)event; assert(0); }
static S32 Wired_PHYLink(struct devUnit *unit) { assert(unit); controlRuns++; return TRUE; }
static void Wired_UpdateLink(struct devUnit *unit) { assert(unit); linkRuns++; }
""" + section("static void\nServiceLink(", worker) + "\n" + section("void\nunit_Process_MainLoop(", worker)

checks = r"""
static void complete(struct USB2_IORequest *io, U32 actual, S32 error)
{
    assert(pending && !completed);
    io->io_Actual = actual;
    io->io_Error = error;
    completed = TRUE;
}

int main(void)
{
    struct USB2_SetupData setup;
    struct USB2_IORequest io = {.io_AllowShortPackets = 0};
    struct devUnit unit = {.unit_USBControlIOReq = &io, .unit_RNDISInitialized = TRUE,
                           .unit_RNDISAppliedFilter = RNDIS_FILTER_DEFAULT};
    __typeof__(*unit.unit_USBRegister) reg;
    __typeof__(*reg.Res_Control) resource = {&setup, 8};
    __typeof__(*unit.unit_ECMNotify) notify = {16};
    __typeof__(*unit.unit_USBInterface) interface = {3};
    unit.unit_USBRegister = &reg;
    unit.unit_USBInterface = &interface;
    reg.Res_Control = &resource;
    unit.unit_ECMNotify = &notify;
    unit.unit_ECMPending = TRUE;
    assert(RNDIS_Signals(&unit) == 16);
    unit.unit_CDCSubclass = CDC_SUBCLASS_RNDIS;
    unit.unit_ControlNeedsSetup = TRUE;
    ServiceLink(&unit);
    assert(!controlRuns && !linkRuns);
    unit.unit_ControlNeedsSetup = FALSE;
    ServiceLink(&unit);
    assert(controlRuns == 1 && !linkRuns);
    unit.unit_Configured = TRUE;
    ServiceLink(&unit);
    assert(controlRuns == 1 && linkRuns == 1);
    unit.unit_Configured = FALSE;
    unit.unit_RNDISInitialized = FALSE;
    ServiceLink(&unit);
    assert(controlRuns == 1 && linkRuns == 1);
    unit.unit_NCMExternal = TRUE;
    unit.unit_CDCSubclass = CDC_SUBCLASS_NCM;
    ServiceLink(&unit);
    assert(controlRuns == 1 && linkRuns == 2);
    unit.unit_NCMExternal = FALSE;
    unit.unit_RNDISInitialized = TRUE;
    unit.unit_CDCSubclass = CDC_SUBCLASS_RNDIS;

    __typeof__(*unit.unit_LinkPort) port = {0};
    __typeof__(*unit.unit_LinkTimer) timer = {0};
    __typeof__(*unit.unit_USBBulkIn) bulkIn = {32}, bulkOut = {64};
    unit.unit_LinkPort = &port;
    unit.unit_LinkTimer = &timer;
    unit.unit_USBBulkIn = &bulkIn;
    unit.unit_USBBulkOut = &bulkOut;
    unit.unit_BeginIOMsgPortBit = 128;
    unit.unit_Running = TRUE;
    reg.Stack_MsgPortBit = 256;
    workerTimer = &timer.Request;
    unit.unit_RNDISPhase = RNDIS_READ;
    unit_Process_MainLoop(&unit);
    assert(workerWakes == 4 && arms == 2 && controlRuns == 4 && linkRuns == 2);
    assert(!unit.unit_Running && !unit.unit_Configured && !unit.unit_Online);
    unit.unit_RNDISPhase = RNDIS_IDLE;

    unit.unit_ECMLink = TRUE;
    unit.unit_RNDISMediaPoll = 1;
    now = 100;
    RNDIS_Service(&unit, FALSE);
    assert(pending && setup.RequestType == 0x21 && setup.Index == 3);
    assert(RNDIS_Signals(&unit) == 24);
    assert(CDC_Get32(io.io_Data) == RNDIS_QUERY);
    RNDIS_Service(&unit, TRUE);
    assert(pending && !completed && unit.unit_RNDISNotices == 1);

    complete(&io, io.io_Length, 0);
    RNDIS_Service(&unit, FALSE);
    assert(pending && setup.RequestType == 0xa1 && !unit.unit_RNDISNotices);
    RNDIS_Service(&unit, TRUE);
    assert(unit.unit_RNDISNotices == 1);
    memset(io.io_Data, 0, 28);
    CDC_Put32(io.io_Data, RNDIS_QUERY | RNDIS_COMPLETE);
    CDC_Put32(io.io_Data + 4, 28);
    CDC_Put32(io.io_Data + 8, unit.unit_RNDISRequest);
    CDC_Put32(io.io_Data + 16, 4);
    CDC_Put32(io.io_Data + 20, 16);
    CDC_Put32(io.io_Data + 24, 1);
    complete(&io, 28, 0);
    RNDIS_Service(&unit, FALSE);
    assert(!pending && !unit.unit_ECMLink && unit.unit_RNDISNotices == 1);
    RNDIS_Service(&unit, FALSE);
    assert(pending && !unit.unit_RNDISNotices);

    /* A device keepalive is answered without a separate synchronous request. */
    CDC_Put32(io.io_Data, RNDIS_KEEPALIVE);
    CDC_Put32(io.io_Data + 4, 12);
    CDC_Put32(io.io_Data + 8, 77);
    complete(&io, 12, 0);
    RNDIS_Service(&unit, FALSE);
    assert(pending && CDC_Get32(io.io_Data) == (RNDIS_KEEPALIVE | RNDIS_COMPLETE));
    assert(CDC_Get32(io.io_Data + 8) == 77);
    complete(&io, 16, 0);
    RNDIS_Service(&unit, FALSE);
    assert(!pending && !io.io_Data && !io.io_AllowShortPackets);

    /* Give a late failure its full backoff once completion has been reaped. */
    unit.unit_RNDISResetPending = TRUE;
    RNDIS_Service(&unit, FALSE);
    assert(pending && CDC_Get32(io.io_Data) == RNDIS_RESET);
    complete(&io, 12, 0);
    now = unit.unit_RNDISDeadline - 100;
    RNDIS_Service(&unit, FALSE);
    assert(pending && io.io_TimeOut == 100);
    now += 1000;
    RNDIS_Service(&unit, FALSE);
    assert(pending && completed && aborted == 1);
    RNDIS_Service(&unit, FALSE);
    assert(!pending && unit.unit_RNDISRetry == now + 5000000);
    RNDIS_Service(&unit, FALSE);
    assert(!pending);
    now = unit.unit_RNDISRetry;
    RNDIS_Service(&unit, FALSE);
    assert(pending);
    RNDIS_CancelControl(&unit);
    assert(!pending && aborted == 2 && !io.io_Data && !io.io_AllowShortPackets);
    unit.unit_RNDISResetPending = FALSE;
    unit.unit_RNDISNotifyDisabled = TRUE;
    unit.unit_ECMPending = FALSE;
    unit.unit_RNDISMediaPoll = now + 5000000;
    unit.unit_RNDISActivity = now;
    RNDIS_Service(&unit, FALSE);
    assert(pending && setup.RequestType == 0xa1 && RNDIS_Signals(&unit) == 8);
    complete(&io, 0, 0);
    RNDIS_Service(&unit, FALSE);
    assert(!pending && !RNDIS_Signals(&unit));
    now += RNDIS_POLL_INTERVAL;
    RNDIS_Service(&unit, FALSE);
    assert(pending && setup.RequestType == 0xa1);
    RNDIS_CancelControl(&unit);
    unit.unit_ECMPending = TRUE;
    unit.unit_RNDISNotifyDisabled = FALSE;
    StartRuntime(&unit, RNDIS_QUERY, 0, now, now + RNDIS_CONTROL_TIMEOUT);
    complete(&io, io.io_Length, 0);
    draining = &unit;
    expectedDeadline = now + RNDIS_FILTER_OPEN_TIMEOUT;
    assert(RNDIS_EnablePromiscuous(&unit) && unit.unit_Promiscuous);
    draining = NULL;
    expectedDeadline = 0;
    assert(!pending && syncFilter == 0x2d && unit.unit_RNDISAppliedFilter == 0x2d);

    /* A reset with addressing loss must reapply the current open's filter. */
    unit.unit_RNDISOperation = RNDIS_RESET;
    U8 resetReply[16] = {0};
    CDC_Put32(resetReply + 12, 1);
    unit.unit_RNDISResetPending = TRUE;
    FinishRuntime(&unit, resetReply, sizeof(resetReply), now);
    assert(unit.unit_RNDISFilterPending && !unit.unit_RNDISAppliedFilter);
    RNDIS_Service(&unit, FALSE);
    assert(pending && CDC_Get32(io.io_Data) == RNDIS_SET && CDC_Get32(io.io_Data + 28) == 0x2d);

    /* Close races with the SET. Account for the sent filter, then restore 0x0d. */
    unit.unit_Promiscuous = FALSE;
    complete(&io, io.io_Length, 0);
    RNDIS_Service(&unit, FALSE);
    memset(io.io_Data, 0, 16);
    CDC_Put32(io.io_Data, RNDIS_SET | RNDIS_COMPLETE);
    CDC_Put32(io.io_Data + 4, 16);
    CDC_Put32(io.io_Data + 8, unit.unit_RNDISRequest);
    complete(&io, 16, 0);
    RNDIS_Service(&unit, FALSE);
    assert(!pending && unit.unit_RNDISAppliedFilter == 0x2d);
    RNDIS_Service(&unit, FALSE);
    assert(pending && CDC_Get32(io.io_Data) == RNDIS_SET && CDC_Get32(io.io_Data + 28) == 0x0d);
    complete(&io, io.io_Length, 0);
    RNDIS_Service(&unit, FALSE);
    memset(io.io_Data, 0, 16);
    CDC_Put32(io.io_Data, RNDIS_SET | RNDIS_COMPLETE);
    CDC_Put32(io.io_Data + 4, 16);
    CDC_Put32(io.io_Data + 8, unit.unit_RNDISRequest);
    complete(&io, 16, 0);
    RNDIS_Service(&unit, FALSE);
    assert(!pending && unit.unit_RNDISAppliedFilter == 0x0d);

    unit.unit_RNDISOperation = RNDIS_SET;
    FinishRuntime(&unit, NULL, 0, now);
    assert(!unit.unit_RNDISResetPending && unit.unit_RNDISFilterRetry == now + RNDIS_FILTER_RETRY_DELAY);

    syncFailures = 1;
    draining = &unit;
    expectedDeadline = now + RNDIS_FILTER_OPEN_TIMEOUT;
    assert(!RNDIS_EnablePromiscuous(&unit) && !unit.unit_Promiscuous);
    draining = NULL;
    expectedDeadline = 0;
    assert(!unit.unit_RNDISAppliedFilter);

    /* An outstanding query may outlive the open budget. Do not steal its request. */
    StartRuntime(&unit, RNDIS_QUERY, 0, now, now + RNDIS_CONTROL_TIMEOUT);
    U64 started = now;
    assert(!RNDIS_EnablePromiscuous(&unit) && !unit.unit_Promiscuous);
    assert(now - started == RNDIS_FILTER_OPEN_TIMEOUT && pending && unit.unit_RNDISOperation == RNDIS_QUERY);
    RNDIS_CancelControl(&unit);

    /* A pending USB read is aborted at the open deadline; a late SET reply cannot enable it. */
    started = now;
    deferAbort = TRUE;
    delayReply = 1;
    draining = &unit;
    expectedDeadline = started + RNDIS_FILTER_OPEN_TIMEOUT;
    assert(!RNDIS_EnablePromiscuous(&unit) && !unit.unit_Promiscuous);
    assert(now - started == RNDIS_FILTER_OPEN_TIMEOUT && pending && !completed);
    assert(!unit.unit_RNDISAppliedFilter);
    deferAbort = FALSE;
    delayReply = 0;
    draining = NULL;
    expectedDeadline = 0;
    assert(io.io_Command == CMD_READ);
    memset(io.io_Data, 0, 16);
    CDC_Put32(io.io_Data, RNDIS_SET | RNDIS_COMPLETE);
    CDC_Put32(io.io_Data + 4, 16);
    CDC_Put32(io.io_Data + 8, unit.unit_RNDISRequest);
    complete(&io, 16, 0);
    RNDIS_Service(&unit, FALSE);
    assert(!pending && !unit.unit_RNDISAppliedFilter && !unit.unit_Promiscuous);

    /* A rejected ordinary filter restore must not suppress media polling. */
    unit.unit_RNDISMediaPoll = now;
    unit.unit_RNDISActivity = now;
    RNDIS_Service(&unit, FALSE);
    assert(pending && CDC_Get32(io.io_Data) == RNDIS_QUERY);
    RNDIS_CancelControl(&unit);

    now = unit.unit_RNDISFilterRetry;
    unit.unit_RNDISActivity = now;
    RNDIS_Service(&unit, FALSE);
    assert(pending && CDC_Get32(io.io_Data) == RNDIS_SET && CDC_Get32(io.io_Data + 28) == 0x0d);
    RNDIS_CancelControl(&unit);
    return 0;
}
"""

macros = [line for line in driver.splitlines() if line.startswith("#define RNDIS_")]
runtime = driver[driver.index("enum RNDISControlPhase"):driver.index("S32\nRNDIS_Setup(")]
with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    source = directory / "rndis_runtime.c"
    binary = directory / "rndis_runtime"
    source.write_text("\n".join([
        host, *macros, section("static void\nIndication("),
        section("static const U8 *\nQueryValue("),
        section("static void\nPrepareFilter("), section("static U32\nDesiredFilter("),
        runtime, worker_test, checks,
    ]))
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=gnu99", "-Wall", "-Wextra", "-Werror",
        str(source), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
    print("RNDIS live control, media status, queued notifications, deadlines and cancellation passed.")
