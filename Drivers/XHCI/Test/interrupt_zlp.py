# SPDX-License-Identifier: GPL-3.0-or-later
"""Check xHCI interrupt and bulk OUT zero-length transfer descriptor boundaries."""

import os
from pathlib import Path
import subprocess
import tempfile


SOURCE = Path(__file__).resolve().parents[1]

STUBS = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef uint32_t U32;
typedef int32_t S32;
#define SEC_CODE
#define TRUE 1
#define FALSE 0
#define CMD_READ 2
#define CMD_WRITE 3
#define USB2Err_Stack_InvalidStructure 1
#define USB2Err_Host_HostError 2
#define USB2Err_Stack_NoMemory 3
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define XHCI_TRB_CHAIN (1U << 4)
#define XHCI_TRB_IOC (1U << 5)
#define XHCI_TRB_ISP (1U << 2)
#define XHCI_TRB_NORMAL 1
#define XHCI_TRB_TYPE(value) ((value) << 10)

struct XHCI_TRB { U32 Parameter, High, Status, Control; };
struct XHCI_Ring { U32 Physical, Enqueue; struct XHCI_TRB TRBs[4]; };
struct XHCI_Slot { struct XHCI_Ring EndPoints[4]; };
struct XHCI_Buffer { struct XHCI_Buffer *Next; U32 Offset, Length, Physical, TRB_Physical; };
struct USB2_EndPointNode { U32 ep_MaxPacketSize, ep_Number; };
struct USB2_HCDNode { struct XHCI_Slot Slot; };
struct Function { U32 fkt_NotifyID; };
struct RealRequest {
    struct USB2_EndPointNode *req_EndPoint;
    struct Function *req_Function;
    struct { U32 io_Length, io_Command, io_AddZeroPackets, io_Error; void *io_Data; } req_Public;
    struct {
        struct { struct XHCI_Slot *Slot; U32 EndPoint, First_TRB, Last_TRB;
            struct XHCI_Buffer *Buffers; } XHCI;
    } req_HCD;
};

static struct XHCI_Buffer storage[2];

static struct XHCI_Slot *XHCI_Slot_Find(struct USB2_HCDNode *hn, U32 id)
{
    return &hn->Slot;
}

static S32 XHCI_Endpoint_Ensure(struct USB2_HCDNode *hn, struct XHCI_Slot *slot,
    struct USB2_EndPointNode *ep, U32 direction)
{
    return TRUE;
}

static S32 XHCI_Buffer_Add(struct USB2_HCDNode *hn, struct RealRequest *req,
    U32 offset, U32 length)
{
    struct XHCI_Buffer *buffer = &storage[offset / 4096];
    *buffer = (struct XHCI_Buffer){NULL, offset, length, 0x2000 + offset, 0};
    if (offset)
        storage[0].Next = buffer;
    else
        req->req_HCD.XHCI.Buffers = buffer;
    return TRUE;
}

static U32 XHCI_Ring_Queue(struct XHCI_Ring *ring, U32 ptr, U32 high,
    U32 status, U32 control)
{
    U32 index = ring->Enqueue++;
    assert(index < 4);
    ring->TRBs[index] = (struct XHCI_TRB){ptr, high, status, control};
    return ring->Physical + index * sizeof(struct XHCI_TRB);
}
"""

TESTS = r"""
static void check(S32 (*build)(struct USB2_HCDNode *, struct RealRequest *),
    U32 command, U32 length, U32 flag, U32 packets, U32 zlp)
{
    struct USB2_HCDNode hn = {0};
    struct Function function = {0};
    struct USB2_EndPointNode ep = {64, 1};
    struct XHCI_Ring *ring = &hn.Slot.EndPoints[command == CMD_READ ? 3 : 2];
    struct RealRequest req = {0};

    ring->Physical = 0x1000;
    req.req_EndPoint = &ep;
    req.req_Function = &function;
    req.req_Public.io_Length = length;
    req.req_Public.io_Data = &req;
    req.req_Public.io_Command = command;
    req.req_Public.io_AddZeroPackets = flag;
    assert(!build(&hn, &req));
    assert(ring->Enqueue == packets + zlp);
    assert(req.req_HCD.XHCI.First_TRB == ring->Physical);
    assert(req.req_HCD.XHCI.Last_TRB == ring->Physical + (ring->Enqueue - 1) * sizeof(struct XHCI_TRB));
    if (packets)
    {
        const struct XHCI_TRB *data = &ring->TRBs[packets - 1];
        assert(!(data->Control & XHCI_TRB_CHAIN));
        assert((data->Status >> 17) == 0);
        assert(!!(data->Control & XHCI_TRB_IOC) == !zlp);
    }
    if (packets > 1)
    {
        assert(ring->TRBs[0].Control & XHCI_TRB_CHAIN);
        assert(!(ring->TRBs[0].Control & XHCI_TRB_IOC));
        assert(ring->TRBs[0].Status >> 17);
    }
    if (zlp)
    {
        const struct XHCI_TRB *zero = &ring->TRBs[packets];
        assert(!zero->Status && !zero->Parameter);
        assert(zero->Control == (XHCI_TRB_TYPE(XHCI_TRB_NORMAL) | XHCI_TRB_IOC));
    }
}

static void check_builder(S32 (*build)(struct USB2_HCDNode *, struct RealRequest *))
{
    check(build, CMD_WRITE, 128, 1, 1, 1);
    check(build, CMD_WRITE, 4160, 1, 2, 1);
    check(build, CMD_WRITE, 128, 0, 1, 0);
    check(build, CMD_WRITE, 127, 1, 1, 0);
    check(build, CMD_READ, 128, 1, 1, 0);
    check(build, CMD_WRITE, 0, 1, 0, 1);
}

int main(void)
{
    check_builder(XHCI_Interrupt_Build);
    check_builder(XHCI_Bulk_Build);
}
"""


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        for header in ("usb2_all.h", "XHCI.h"):
            (tmp / header).write_text("")
        harness = tmp / "interrupt_zlp.c"
        harness.write_text(STUBS + (SOURCE / "Interrupt_Build.c").read_text() + (SOURCE / "Bulk_Build.c").read_text() + TESTS)
        binary = tmp / "interrupt_zlp"
        subprocess.run(
            [os.environ.get("CC", "cc"), "-std=c99", "-I", str(tmp), str(harness), "-o", str(binary)],
            check=True,
        )
        subprocess.run([str(binary)], check=True)
    print("xHCI interrupt and bulk OUT zero-length transfer checks passed.")


if __name__ == "__main__":
    main()
