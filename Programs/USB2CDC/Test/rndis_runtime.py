# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise live RNDIS control phases without a USB device."""

import os
from pathlib import Path
import subprocess
import tempfile


root = Path(__file__).resolve().parents[3]
driver = (root / "Drivers/Ethernet/CDC_ECM/src/RNDIS_Setup.c").read_text()


def section(signature):
    start = driver.index(signature)
    return driver[start:driver.index("\n// --", start)]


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
    struct USB2_IORequest *unit_USBControlIOReq;
    struct { struct { struct USB2_SetupData *SetupData; U32 MsgPortBit; } *Res_Control; } *unit_USBRegister;
    struct { U32 MsgPortBit; } *unit_ECMNotify;
    struct { U8 IFC_Num; } *unit_USBInterface;
    U64 unit_RNDISActivity, unit_RNDISRetry, unit_RNDISDeadline, unit_RNDISMediaPoll, unit_RNDISResponsePoll, unit_RNDISNotifyRetry;
    S32 unit_RNDISNotifyDisabled, unit_ECMPending;
    U32 unit_RNDISOperation, unit_RNDISPhase, unit_RNDISRequest;
    U8 unit_RNDISShorts, unit_RNDISAborting, unit_RNDISNotices, unit_RNDISControl[1024];
    S32 unit_RNDISResetPending, unit_RNDISFilterPending, unit_ECMLink;
};

static U64 now;
static S32 pending, completed, aborted;

static U64 Now(void) { return now; }
static void SendIO(PTR io)
{
    assert(io && !pending);
    pending = TRUE;
    completed = FALSE;
}
static S32 CheckIO(PTR io) { assert(io && pending); return completed; }
static void WaitIO(PTR io)
{
    assert(CheckIO(io));
    pending = FALSE;
}
static void AbortIO(PTR io)
{
    assert(io && pending && !completed);
    completed = TRUE;
    aborted++;
}
static struct {
    void (*SendIO)(PTR);
    S32 (*CheckIO)(PTR);
    void (*WaitIO)(PTR);
    void (*AbortIO)(PTR);
} exec = { SendIO, CheckIO, WaitIO, AbortIO }, *IExec = &exec;

static U32 CDC_Get32(const U8 *p)
{
    return p[0] | (U32)p[1] << 8 | (U32)p[2] << 16 | (U32)p[3] << 24;
}
static void CDC_Put32(U8 *p, U32 value)
{
    for (U32 i = 0; i < 4; i++)
        p[i] = value >> (8 * i);
}
"""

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
    struct devUnit unit = {.unit_USBControlIOReq = &io};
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
        section("static const U8 *\nQueryValue("), runtime, checks,
    ]))
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=gnu99", "-Wall", "-Wextra", "-Werror",
        str(source), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
    print("RNDIS live control, media status, queued notifications, deadlines and cancellation passed.")
