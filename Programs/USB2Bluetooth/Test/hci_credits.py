# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the USB HCI credit wait and deferred-event ordering."""

import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "Drivers/Bluetooth/USBHCI/src/StartCommand.c").read_text()
chunk = source[source.index("static void\nDeferEvent("):source.rindex("\n// --")]
event_source = (root / "Drivers/Bluetooth/USBHCI/src/ReadEventChunk.c").read_text()
packet_start = event_source.index("static S32\nBTUSB_EventPacket(")
packet = event_source[packet_start:event_source.index("\n// --", packet_start)]
entry = (root / "Drivers/Bluetooth/USBHCI/src/DriverEntry.c").read_text()
cleanup = entry.index("\t\tusb->Cancel = NULL;\n\t\tusb->PrefetchEvents = FALSE;")
cleanup = entry[cleanup:entry.index("\n\t\tReplyMsg( &probe->Message );", cleanup)]


host = r"""
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef int32_t S32;
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
#define BTUSB_DEFERRED_EVENTS 8
#define USB2Err_Host_Overflow (-6)
#define BT_HCI_TRANSPORT_TIMEOUT (-1000)
#define HCI_USB_TIMEOUT 1000
#define HCI_RESET_OPCODE 0x0c03
#define HCI_READY_TIMEOUT 4000
#define TRUE 1
#define FALSE 0
#define CMD_WRITE 3
#define REQTYPE_Write 0
#define REQTYPE_Class 32
#define REQTYPE_Interface 1
#define USB2Err_Stack_InvalidStructure (-7)
#define USB2Err_Host_RuntPacket (-8)
#define USB2Err_Host_HostError (-10)
#define USB2Err_Host_Timeout (-11)
#define USB2Err_Host_Stall (-12)
#define IOERR_ABORTED (-13)
enum BTUSBEventRead {BTUSB_EVENT_IDLE, BTUSB_EVENT_PREFETCH, BTUSB_EVENT_ON_DEMAND};
#define LE_SWAP16(x) (x)

typedef void *PTR;
struct USB2_SetupData {
    U8 RequestType, RequestCode;
    U16 Value, Index, Length;
};
struct USB2_IORequest {
    struct USB2_SetupData *io_SetupData;
    U32 io_Command, io_SetupLength, io_Length, io_TimeOut, io_Actual;
    PTR io_Data;
    S32 io_Error;
};
struct USB2_EPResource {
    struct USB2_IORequest *IORequests[1];
    struct USB2_SetupData *SetupData;
    U32 BufferSize;
};
struct USB2_Register { struct USB2_EPResource *Res_Control; };


struct BTUSB {
    struct USB2_Register *Registration;
    struct USB2_EPResource *Events;
    struct USB2IFace {S32 (*USB2_EPRes_Destall)(struct USB2_EPResource *);} *USB2;
    U32 FrameUsed, EventOffset, EventBytes;
    U8 EventPollOnly, EventHalted;
    enum BTUSBEventRead EventPending;
    U64 ReadDeadline, ResponseDeadline;
    U16 CommandOpcode, UncertainOpcode;
    U8 ResponsePending, CheckingReadiness, CommandRecipient, InterfaceNumber;
    U16 DeferredLength[BTUSB_DEFERRED_EVENTS];
    U8 DeferredEvents[BTUSB_DEFERRED_EVENTS][257];
    U8 DeferredCount, DeferredHead, CommandCredits, CommandCreditUnknown;
    U8 ResetRetried, UncertainResponse;
};

static U64 now;
static U32 reads, trace, sends;
static S32 startError, transferError, packetMode, packetError, packetResult, clearResult;
static U32 packetLength, eventRequests, clears;
static S32 CheckIO(PTR io) { assert(io); return TRUE; }
static void BTUSB_QueueEvent(struct BTUSB *usb, enum BTUSBEventRead kind)
{
    assert(usb->EventPending == BTUSB_EVENT_IDLE && !usb->EventHalted);
    usb->EventPending = kind;
    eventRequests++;
}
static S32 Destall(struct USB2_EPResource *resource)
{
    assert(resource);
    clears++;
    return clearResult;
}

static S32 CommandStop(struct BTUSB *usb) { (void)usb; return startError; }
#define BTUSB_StopError CommandStop
static void SendIO(struct USB2_IORequest *io)
{
    assert(io->io_Command == CMD_WRITE && io->io_Data);
    sends++;
}
static S32 BTUSB_Wait(struct BTUSB *usb, struct USB2_IORequest *io)
{
    if (packetMode) {
        assert(usb->Events->IORequests[0] == io);
        io->io_Error = packetError;
        io->io_Actual = packetLength;
        return packetResult;
    }
    assert(usb && io->io_Data && sends);
    io->io_Actual = transferError ? 0 : io->io_Length;
    return transferError;
}
static void BTUSB_CancelEvent(struct BTUSB *usb) { assert(usb->UncertainResponse); }
static void CopyMem(const void *src, void *dst, U32 len) { memcpy(dst, src, len); }
static U64 BTUSB_Now(struct BTUSB *usb) { (void)usb; return now; }
static S32 BTUSB_ReadWireEvent(struct BTUSB *usb, const U8 **data, U32 *size)
{
    if (trace == 3) return BT_HCI_TRANSPORT_TIMEOUT;
    static const U8 async[] = {5, 4, 0, 0x34, 0x02, 0x13};
    static const U8 grant[] = {0x0e, 3, 1, 0, 0};
    static const U8 old[] = {0x0e, 4, 1, 1, 0, 0};
    assert(usb->ReadDeadline > now);
    now++;
    reads++;
    *data = async;
    *size = sizeof(async);
    if (reads == 2 && trace != 2) {
        usb->CommandCredits = 1;
        *data = trace == 0 ? grant : old;
        *size = trace == 0 ? sizeof(grant) : sizeof(old);
        usb->UncertainResponse = 0;
    }
    return 0;
}
"""

cleanup_context = r"""
#undef BTUSB_StopError
typedef int BOOL;
#define FALSE 0
#define DebugPrintF(...) ((void)0)
enum BTHCIResult {BT_HCI_OK, BT_HCI_READ_ERROR, BT_LE_CANCELLED, BT_RFCOMM_CANCELLED, BT_SCO_CANCELLED, BT_SCO_RESTORE_ERROR};
struct BTHCIError {U16 Opcode; U8 Status; S32 TransportError;};
struct CleanupUSB {const U32 *Cancel; BOOL PrefetchEvents;};
static U32 resets;
static S32 usbError;
static struct BTHCIError resetFailure;

static S32 BTUSB_StopError(const struct CleanupUSB *usb)
{
    assert(!usb->Cancel && !usb->PrefetchEvents);
    return usbError;
}
static enum BTHCIResult BTUSB_ResetController(void *bt2, const struct CleanupUSB *usb,
    const void *transport, struct BTHCIError *error)
{
    (void)bt2;
    (void)transport;
    assert(!usb->Cancel && !usb->PrefetchEvents);
    resets++;
    *error = resetFailure;
    return error->TransportError ? BT_HCI_READ_ERROR : BT_HCI_OK;
}
struct CleanupProbe {enum BTHCIResult Result; struct BTHCIError *Error;};

static void FinishCancel(struct CleanupProbe *probe, BOOL cancelled)
{
    struct CleanupUSB storage = {&(const U32){1}, 1};
    struct CleanupUSB *usb = &storage;
    struct BTHCIError cleanupError;
    enum BTHCIResult cleanupResult;
    S32 stopError;
    struct {S32 HCI;} transport;
    void *bt2 = NULL;
""" + cleanup + "\n}\n"

checks = r"""
int main(void)
{
    struct BTUSB usb = {0};
    struct BTHCIError error = {0};
    struct CleanupProbe probe = {BT_LE_CANCELLED, &error};

    FinishCancel(&probe, 1);
    assert(resets == 1 && probe.Result == BT_LE_CANCELLED);
    resetFailure = (struct BTHCIError){0x0c03, 1, -7};
    FinishCancel(&probe, 1);
    assert(resets == 2 && probe.Result == BT_HCI_READ_ERROR && error.Opcode == 0x0c03 &&
           error.Status == 1 && error.TransportError == -7);
    probe.Result = BT_LE_CANCELLED;
    usbError = -6;
    FinishCancel(&probe, 1);
    assert(resets == 2 && probe.Result == BT_HCI_READ_ERROR && !error.Opcode &&
           !error.Status && error.TransportError == -6);
    probe.Result = BT_RFCOMM_CANCELLED;
    usbError = 0;
    FinishCancel(&probe, 1);
    assert(resets == 3 && probe.Result == BT_RFCOMM_CANCELLED);

    assert(!WaitForCommandState(&usb, 0) && usb.CommandCredits == 1 && reads == 2);
    assert(usb.DeferredCount == 1 && usb.DeferredEvents[0][0] == 5 && !usb.ReadDeadline);
    trace = 1;
    reads = 0;
    usb.UncertainResponse = 1;
    assert(!WaitForCommandState(&usb, 1) && usb.DeferredCount == 2 && !usb.UncertainResponse);

    trace = 2;
    reads = 0;
    usb.CommandCredits = 0;
    usb.DeferredCount = 7;
    assert(WaitForCommandState(&usb, 0) == USB2Err_Host_Overflow && reads == 1);
    assert(!usb.ReadDeadline);
    assert(!CanRetryReset(&usb, HCI_RESET_OPCODE, BT_HCI_TRANSPORT_TIMEOUT));
    usb.CommandCreditUnknown = 1;
    assert(!CanRetryReset(&usb, HCI_RESET_OPCODE, BT_HCI_TRANSPORT_TIMEOUT));
    usb.CheckingReadiness = 1;
    assert(CanRetryReset(&usb, HCI_RESET_OPCODE, BT_HCI_TRANSPORT_TIMEOUT));
    assert(!CanRetryReset(&usb, HCI_RESET_OPCODE, USB2Err_Host_Overflow));
    usb.ResetRetried = 1;
    assert(!CanRetryReset(&usb, HCI_RESET_OPCODE, BT_HCI_TRANSPORT_TIMEOUT));

    struct USB2_SetupData setup = {0};
    struct USB2_IORequest io = {0};
    struct USB2_EPResource control = {.IORequests = {&io}, .SetupData = &setup, .BufferSize = 64};
    struct USB2_Register reg = {&control};
    const U8 first[] = {1, 0, 0};
    const U8 second[] = {2, 0, 0};
    usb = (struct BTUSB){.Registration = &reg, .CommandCredits = 1};
    startError = -9;
    assert(BTUSB_StartCommand(&usb, first, sizeof(first)) == -9);
    assert(!sends && usb.CommandCredits == 1 && !usb.UncertainResponse);
    startError = 0;
    transferError = -9;
    assert(BTUSB_StartCommand(&usb, first, sizeof(first)) == -9);
    assert(sends == 1 && !usb.CommandCredits && !io.io_Actual &&
           usb.UncertainResponse && usb.UncertainOpcode == 1);
    transferError = 0;
    trace = 3;
    assert(BTUSB_StartCommand(&usb, second, sizeof(second)) == BT_HCI_TRANSPORT_TIMEOUT);
    assert(sends == 1 && usb.UncertainResponse && usb.UncertainOpcode == 1);
    trace = 1;
    reads = 0;
    assert(!BTUSB_StartCommand(&usb, second, sizeof(second)));
    assert(sends == 2 && !usb.UncertainResponse && usb.ResponsePending &&
           usb.CommandOpcode == 2 && !usb.CommandCredits && usb.DeferredCount == 1);

    struct USB2IFace iface = {Destall};
    usb = (struct BTUSB){.Events = &control, .USB2 = &iface, .EventPollOnly = TRUE};
    packetMode = 1;
    packetLength = 6;
    packetResult = IOERR_ABORTED;
    assert(BTUSB_EventPacket(&usb) == IOERR_ABORTED && usb.EventBytes == 6 &&
           !usb.EventOffset && !clears);
    packetLength = 0;
    packetError = packetResult = USB2Err_Host_Stall;
    assert(BTUSB_EventPacket(&usb) == USB2Err_Host_Stall && usb.EventHalted && !clears);
    assert(BTUSB_EventPacket(&usb) == USB2Err_Host_Stall && eventRequests == 2 && !clears);
    usb.EventPollOnly = FALSE;
    assert(BTUSB_EventPacket(&usb) == USB2Err_Host_Stall && usb.EventHalted && clears == 1);
    clearResult = TRUE;
    packetError = packetResult = 0;
    packetLength = 6;
    assert(!BTUSB_EventPacket(&usb) && !usb.EventHalted && usb.EventBytes == 6 && clears == 2);

    probe.Result = BT_SCO_CANCELLED;
    FinishCancel(&probe, 1);
    assert(resets == 4 && probe.Result == BT_HCI_READ_ERROR && error.TransportError == -7);
    probe.Result = BT_SCO_RESTORE_ERROR;
    FinishCancel(&probe, 1);
    assert(resets == 5 && probe.Result == BT_SCO_RESTORE_ERROR);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    unit = directory / "credits.c"
    binary = directory / "credits"
    unit.write_text("\n".join([host, chunk, packet, cleanup_context, checks]))
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
         str(unit), "-o", str(binary)], check=True,
    )
    subprocess.run([str(binary)], check=True)
    print("USB HCI command retirement, completed event retention, and LE/SCO cleanup passed.")
