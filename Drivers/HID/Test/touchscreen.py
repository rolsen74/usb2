# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise touchscreen descriptor parsing, driver binding and pointer output."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
HID = ROOT / "Drivers/HID"
SOURCES = (
    "Report_Parse", "Report_Parse_Main", "Report_Parse_Global", "Report_Parse_Local",
    "Report_Read_Item", "Report_Add_Usage", "Report_Get_Usage", "Report_Read_Value",
    "Report_Read_Axis", "Report_Bind_Drivers", "Touch_Data", "Touch_Calibration", "Touch_Publish", "Touch_Snapshot",
    "Node_Bit_Alloc", "Node_Bit_Free", "Node_Global_Alloc", "Node_Global_Free",
    "Node_Report_Alloc", "Node_Report_Free", "Node_Usage_Alloc", "Node_Usage_Free",
)

STUBS = r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void *PTR;
typedef const char *STR;
typedef uint8_t U8;
typedef int8_t S8;
typedef uint16_t U16;
typedef int16_t S16;
typedef uint32_t U32;
typedef int32_t S32;
typedef uint64_t U64;
typedef int64_t S64;
typedef U64 USB2_ID;

#define INC_PRIVATE_USB2_ALL_H
#define SEC_CODE
#define UNUSED __attribute__((unused))
#define TRUE 1
#define FALSE 0
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#define MEM_SET memset
#define MEM_COPY(src,dst,n) memcpy(dst,src,n)
#define MEM_ALLOCVEC(n,clear) calloc(1,n)
#define MEM_FREEVEC free
#define USBDEBUG(...) ((void)0)
#define USBERROR(...) ((void)0)

struct USB2_Node { struct USB2_Node *next; PTR un_Data; };
struct USB2_Header { struct USB2_Node *uh_Head; };
struct USBBase { struct USB2_Header usb_HID_Touches; int usb_HID_Semaphore; };
#define SEMAPHORE_OBTAIN(s) ((void)(s))
#define SEMAPHORE_RELEASE(s) ((void)(s))

struct Task { struct { int ln_Pri; } tc_Node; };
struct RealRequest { struct { U8 *io_Data; U32 io_Actual, io_Length; } req_Public; };
#define DUMMY(name) struct name { int unused; }
DUMMY(USB2_MsgPort); DUMMY(IOStdReq); DUMMY(InputEvent); DUMMY(TimeRequest);
DUMMY(TimeVal); DUMMY(Preferences);
DUMMY(USB2_Semaphore); DUMMY(USB2_ASync);
/* Public gamepad declarations */
#define Header_Head(head) ((PTR)(head)->uh_Head)
#define Node_Next(node) ((PTR)((struct USB2_Node *)(node))->next)
#define NODE_ADDTAIL(head,node) addtail(head, &(node)->Node)
#define NODE_REMHEAD(head) remhead(head)
static void addtail(struct USB2_Header *head, struct USB2_Node *node)
{
    struct USB2_Node **link = &head->uh_Head;
    while (*link)
        link = &(*link)->next;
    node->next = NULL;
    *link = node;
}
static PTR remhead(struct USB2_Header *head)
{
    struct USB2_Node *node = head->uh_Head;
    if (node)
        head->uh_Head = node->next;
    return node;
}

enum TaskReturn { TASK_Return_Okay, TASK_Return_Stack_Okay };
#define TASK_START(...) (TASK_Return_Okay)
#include "HID.h"

#define POINTER_STUB(name) \
    void name(struct USBBase *base, struct HID_ReportNode *node, struct RealRequest *req) {}
POINTER_STUB(__Mouse_Data)
POINTER_STUB(Tablet_Data)
POINTER_STUB(HID_Gamepad_Data)
POINTER_STUB(HID_Media_Data)
S32 HID_Pointer_Init(struct USBBase *base, PTR data, PTR in) { return 0; }
void HID_Pointer_Main(struct USBBase *base, PTR data, PTR in) {}
void HID_Pointer_Free(struct USBBase *base, PTR data, PTR in) {}
S32 __Keyboard_Init(struct USBBase *base, PTR data, PTR in) { return 0; }
void __Keyboard_Main(struct USBBase *base, PTR data, PTR in) {}
void __Keyboard_Free(struct USBBase *base, PTR data, PTR in) {}

static U32 positions, presses, releases;

void Input_Pointer_Position(struct USBBase *base, struct HID_ReportNode *node, U32 tablet, U32 buttons)
{
    assert(!tablet);
    assert(node->Pointer_RangeX == 256 && node->Pointer_RangeY == 256);
    positions++;
}

void HID_Mouse_Button(struct USBBase *base, struct HID_ReportNode *node, U32 index, U32 down)
{
    assert(index == 0);
    if (down && !node->Buttons) {
        presses++;
        node->Buttons = 1;
    }
    if (!down && node->Buttons) {
        releases++;
        node->Buttons = 0;
    }
}
"""

TESTS = r"""
#define TOUCH_SCREEN 0x05,0x0d, 0x09,0x04, 0xa1,0x01
#define BYTE_FIELDS 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x01
#define TIP 0x09,0x42, 0x81,0x02
#define XY 0x05,0x01, 0x09,0x30, 0x09,0x31, 0x95,0x02, 0x81,0x02
#define FINGER 0x05,0x0d, 0x09,0x22, 0xa1,0x02, BYTE_FIELDS, TIP, \
               0x09,0x51, 0x81,0x02, XY, 0xc0
#define COUNT 0x05,0x0d, 0x09,0x54, 0x95,0x01, 0x81,0x02
#define SCAN_TIME 0x09,0x56, 0x81,0x02

static struct HID_ReportNode *setup(struct USBBase *base, struct HIDData *hd, U8 *descriptor, U32 size)
{
    static struct Task task;
    hd->TaskAdr = &task;
    hd->ReportBuffer = descriptor;
    hd->ReportSize = size;
    assert(!Report_Parse(base, hd));
    assert(!Report_Bind_Drivers(base, hd));
    struct HID_ReportNode *node = Header_Head(&hd->Reports);
    assert(node->Pointer_Data == Touch_Data);
    positions = presses = releases = 0;
    node->TouchSnapshot.InterfaceID = 5;
    node->TouchNode.un_Data = node;
    base->usb_HID_Touches.uh_Head = &node->TouchNode;
    return node;
}

static void cleanup(struct USBBase *base, struct HIDData *hd)
{
    base->usb_HID_Touches.uh_Head = NULL;
    Node_Report_Free(base, remhead(&hd->Reports));
    for (size_t i = 0; i < 256; i++)
        free(hd->Layouts[i]);
}

#define SEND(...) send(base, node, (U8[]){__VA_ARGS__}, sizeof((U8[]){__VA_ARGS__}))
static void send(struct USBBase *base, struct HID_ReportNode *node, U8 *data, U32 size)
{
    struct RealRequest req = { {data, size, size} };
    node->Pointer_Data(base, node, &req);
}

static void single_touch(struct USBBase *base)
{
    U8 descriptor[] = {TOUCH_SCREEN, BYTE_FIELDS, TIP, XY, 0xc0};
    struct HIDData hd = {0};
    struct HID_ReportNode *node = setup(base, &hd, descriptor, sizeof(descriptor));
    SEND(0, 0, 0);
    assert(positions == 0 && presses == 0);
    SEND(1, 40, 60);
    assert(node->Pointer_X == 40 && node->Pointer_Y == 60 && presses == 1);
    SEND(1, 50, 70);
    assert(node->Pointer_X == 50 && node->Pointer_Y == 70 && presses == 1);
    SEND(0, 0, 0);
    assert(node->Pointer_X == 50 && positions == 3 && releases == 1);
    cleanup(base, &hd);
}

static void parallel_touch(struct USBBase *base)
{
    U8 descriptor[] = {TOUCH_SCREEN, 0x85,0x01, FINGER, FINGER, COUNT, 0xc0};
    struct HIDData hd = {0};
    struct HID_ReportNode *node = setup(base, &hd, descriptor, sizeof(descriptor));
    SEND(1, 1, 0, 10, 20, 1, 8, 90, 90, 1);
    assert(node->Pointer_X == 10 && presses == 1);
    SEND(1, 1, 8, 90, 90, 1, 0, 30, 40, 2);
    assert(node->Pointer_X == 30 && node->Pointer_Y == 40 && presses == 1);
    SEND(1, 1, 8, 90, 90, 0, 0, 30, 40, 2);
    assert(node->Pointer_X == 30 && releases == 1);
    SEND(1, 1, 8, 90, 90, 0, 0, 0, 0, 1);
    assert(presses == 1);
    SEND(1, 1, 8, 90, 90, 0, 0, 0, 0, 0);
    assert(node->TouchSnapshot.Count == 0);
    SEND(1, 1, 9, 95, 95, 0, 0, 0, 0, 1);
    assert(node->Pointer_X == 95 && presses == 2);
    cleanup(base, &hd);
}

static void hybrid_touch(struct USBBase *base)
{
    U8 descriptor[] = {TOUCH_SCREEN, 0x85,0x01, FINGER, COUNT, SCAN_TIME, 0xc0};
    struct HIDData hd = {0};
    struct HID_ReportNode *node = setup(base, &hd, descriptor, sizeof(descriptor));
    SEND(1, 1, 4, 10, 20, 2, 1);
    assert(positions == 0);
    SEND(1, 1, 8, 80, 90, 0, 2);
    assert(positions == 0 && presses == 0 && node->TouchSnapshot.Sequence == 0);
    SEND(1, 1, 4, 10, 20, 2, 3);
    SEND(1, 1, 8, 80, 90, 0, 3);
    assert(node->Pointer_X == 10 && presses == 1);
    struct USB2_HIDTouchFrame snapshot = {0};
    assert(HID_Touch_Snapshot(base, 5, &snapshot, sizeof(snapshot) - 1) == sizeof(snapshot));
    assert(snapshot.Sequence == 0);
    assert(HID_Touch_Snapshot(base, 5, &snapshot, sizeof(snapshot)) == sizeof(snapshot));
    assert(snapshot.Sequence == 1 && snapshot.Count == 2 && snapshot.ScanTime == 3);
    assert(snapshot.Contacts[0].ID == 4 && snapshot.Contacts[1].ID == 8);
    SEND(1, 1, 8, 80, 90, 2, 4);
    assert(positions == 1 && releases == 0);
    SEND(1, 1, 4, 20, 30, 0, 4);
    assert(node->Pointer_X == 20 && positions == 2 && releases == 0);
    SEND(1, 0, 4, 20, 30, 1, 5);
    assert(presses == 1 && releases == 1);
    cleanup(base, &hd);
}

static void usage_resolution(struct USBBase *base)
{
    U8 descriptor[] = {
        0x05,0x0d, 0x09,0x02, 0x05,0x01, 0xa1,0x01,
        0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x95,0x04,
        0x09,0x30, 0xa9,0x01, 0x09,0x31, 0x09,0x32, 0xa9,0x00,
        0xa9,0x01, 0x09,0x33, 0x09,0x34, 0xa9,0x00,
        0x0b,0x42,0x00,0x0d,0x00, 0x81,0x02, 0xc0
    };
    struct HIDData hd = { .ReportBuffer = descriptor, .ReportSize = sizeof(descriptor) };
    struct HID_ReportNode *node;
    struct HID_BitNode *bits;

    assert(!Report_Parse(base, &hd));
    node = Header_Head(&hd.Reports);
    assert(node->UsageID == 0x00010002);
    bits = Header_Head(&node->BitHeader);
    assert(Report_Get_Usage(bits,0,FALSE) == 0x00010030);
    assert(Report_Get_Usage(bits,1,FALSE) == 0x00010031);
    assert(Report_Get_Usage(bits,2,FALSE) == 0x00010033);
    assert(Report_Get_Usage(bits,3,FALSE) == 0x000d0042);
    cleanup(base, &hd);
}

static void calibration(struct USBBase *base)
{
    struct HIDData hd = {0};
    struct HID_ReportNode node = {.HIDData = &hd};
    struct USB2_HIDTouchCalibration config = { .MaximumX = 65535, .MaximumY = 65535, .Rotation = 1 };
    struct USB2_HIDTouchCalibration reply = {0};

    node.TouchSnapshot.InterfaceID = 5;
    node.TouchNode.un_Data = &node;
    base->usb_HID_Touches.uh_Head = &node.TouchNode;
    assert(HID_Touch_Calibration(base,5,&config,sizeof(config),TRUE) == sizeof(config));
    assert(HID_Touch_Calibration(base,5,&reply,sizeof(reply),FALSE) == sizeof(reply));
    assert(reply.Rotation == 1 && reply.MaximumX == 65535);
    config.MaximumX = 0;
    assert(!HID_Touch_Calibration(base,5,&config,sizeof(config),TRUE));
    node.Pointer_X = 255;
    node.Pointer_Y = 0;
    node.Pointer_RangeX = node.Pointer_RangeY = 256;
    HID_Touch_Adjust(base,&node);
    assert(node.Pointer_X == 65535 && node.Pointer_Y == 65535);
    assert(node.Pointer_RangeX == 65536 && node.Pointer_RangeY == 65536);
    base->usb_HID_Touches.uh_Head = NULL;
}

int main(void)
{
    struct USBBase base = {0};
    usage_resolution(&base);
    calibration(&base);
    single_touch(&base);
    parallel_touch(&base);
    hybrid_touch(&base);
    return 0;
}
"""


def main():
    public = (ROOT / "inc_Public/devices/usb2.h").read_text()
    gamepads = public[public.index("#define USB2_GAMEPAD_AXES"):public.index("enum USB2_StackState")]
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "usb2_all.h").write_text("")
        harness = tmp / "touchscreen.c"
        harness.write_text(STUBS.replace("/* Public gamepad declarations */", gamepads) + "\n" + "\n".join(
            (HID / f"{name}.c").read_text() for name in SOURCES
        ) + "\n" + TESTS)
        binary = tmp / "touchscreen"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c99", "-I", str(tmp),
                        "-I", str(HID), str(harness), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
    print("Single-touch and parallel/hybrid touchscreen pointer checks passed.")


if __name__ == "__main__":
    main()
