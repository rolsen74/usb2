# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the USB HCI credit wait and deferred-event ordering."""

import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "Drivers/Bluetooth/USBHCI/src/StartCommand.c").read_text()
chunk = source[source.index("static void\nDeferEvent("):source.index("S32\nBTUSB_StartCommand(")]
entry = (root / "Drivers/Bluetooth/USBHCI/src/DriverEntry.c").read_text()
cleanup = entry.index("\t\tusb->Cancel = NULL;\n\t\tusb->PrefetchEvents = FALSE;")
cleanup = entry[cleanup:entry.index("\n\t\tReplyMsg( &probe->Message );", cleanup)]


host = r"""
#include <assert.h>
#include <stdint.h>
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

struct BTUSB {
    U64 ReadDeadline;
    U16 DeferredLength[BTUSB_DEFERRED_EVENTS];
    U8 DeferredEvents[BTUSB_DEFERRED_EVENTS][257];
    U8 DeferredCount, DeferredHead, CommandCredits, CommandCreditUnknown;
    U8 ResetRetried, UncertainResponse;
};

static U64 now;
static U32 reads, trace;
static void CopyMem(const void *src, void *dst, U32 len) { memcpy(dst, src, len); }
static U64 BTUSB_Now(struct BTUSB *usb) { (void)usb; return now; }
static S32 BTUSB_ReadWireEvent(struct BTUSB *usb, const U8 **data, U32 *size)
{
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
typedef int BOOL;
#define FALSE 0
#define DebugPrintF(...) ((void)0)
enum BTHCIResult {BT_HCI_OK, BT_HCI_READ_ERROR, BT_LE_CANCELLED, BT_RFCOMM_CANCELLED};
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
    assert(CanRetryReset(&usb, HCI_RESET_OPCODE, BT_HCI_TRANSPORT_TIMEOUT));
    assert(!CanRetryReset(&usb, HCI_RESET_OPCODE, USB2Err_Host_Overflow));
    usb.ResetRetried = 1;
    assert(!CanRetryReset(&usb, HCI_RESET_OPCODE, BT_HCI_TRANSPORT_TIMEOUT));
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    unit = directory / "credits.c"
    binary = directory / "credits"
    unit.write_text("\n".join([host, chunk, cleanup_context, checks]))
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
         str(unit), "-o", str(binary)], check=True,
    )
    subprocess.run([str(binary)], check=True)
    print("USB HCI credits, deferred events, Reset retry and LE cleanup reporting passed.")
