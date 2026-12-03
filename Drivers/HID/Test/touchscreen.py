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
    "Report_Read_Axis", "Report_Bind_Drivers", "Touch_Data", "Touch_Calibration", "Touch_Publish", "Touch_Snapshot", "TouchPad_Frame", "Tablet_Data", "Gamepad_Data",
    "Node_Bit_Alloc", "Node_Bit_Free", "Node_Global_Alloc", "Node_Global_Free",
    "Node_Report_Alloc", "Node_Report_Free", "Node_Usage_Alloc", "Node_Usage_Free",
    "Raw_Snapshot", "PID_Allocate",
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
struct USBBase { struct USB2_Header usb_HID_Touches, usb_HID_PID; int usb_HID_Semaphore; };
#define SEMAPHORE_OBTAIN(s) ((void)(s))
#define SEMAPHORE_RELEASE(s) ((void)(s))

struct Task { struct { int ln_Pri; } tc_Node; };
struct RealRequest { struct { U8 *io_Data; U32 io_Actual, io_Length; } req_Public; };
#define DUMMY(name) struct name { int unused; }
DUMMY(USB2_MsgPort); DUMMY(IOStdReq); DUMMY(InputEvent); DUMMY(TimeRequest);
DUMMY(TimeVal); DUMMY(Preferences); DUMMY(Message);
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
POINTER_STUB(HID_Media_Data)
S32 HID_Pointer_Init(struct USBBase *base, PTR data, PTR in) { return 0; }
void HID_Pointer_Main(struct USBBase *base, PTR data, PTR in) {}
void HID_Pointer_Free(struct USBBase *base, PTR data, PTR in) {}
S32 __Keyboard_Init(struct USBBase *base, PTR data, PTR in) { return 0; }
void __Keyboard_Main(struct USBBase *base, PTR data, PTR in) {}
void __Keyboard_Free(struct USBBase *base, PTR data, PTR in) {}

static U32 positions, presses, releases;

static S32 motion_x, motion_y, scroll_x, scroll_y;

void Input_Mouse_Move(struct USBBase *base, struct HID_ReportNode *node, S32 x, S32 y)
{
    motion_x += x;
    motion_y += y;
}

void Input_Mouse_Scroll(struct USBBase *base, struct HID_ReportNode *node, S32 value, S32 horizontal)
{
    if (horizontal)
        scroll_x += value;
    else
        scroll_y += value;
}

void Input_Pointer_Position(struct USBBase *base, struct HID_ReportNode *node, U32 tablet, U32 buttons)
{
    if (!tablet)
        assert(node->Pointer_RangeX == 256 && node->Pointer_RangeY == 256);
    positions++;
}

void HID_Mouse_Button(struct USBBase *base, struct HID_ReportNode *node, U32 index, U32 down)
{
    U8 bit = 1U << index;

    if (down && !(node->Buttons & bit)) {
        presses++;
        node->Buttons |= bit;
    }
    if (!down && (node->Buttons & bit)) {
        releases++;
        node->Buttons &= ~bit;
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
    assert(HID_Touch_Snapshot(base, 5, &snapshot, sizeof(snapshot) - 1, FALSE) == sizeof(snapshot));
    assert(snapshot.Sequence == 0);
    assert(HID_Touch_Snapshot(base, 5, &snapshot, sizeof(snapshot), FALSE) == sizeof(snapshot));
    assert(snapshot.Sequence == 1 && snapshot.Count == 2 && snapshot.ScanTime == 3);
    assert(snapshot.Contacts[0].ID == 4 && snapshot.Contacts[1].ID == 8);
    SEND(1, 1, 8, 80, 90, 2, 4);
    assert(positions == 1 && releases == 0);
    SEND(1, 1, 4, 20, 30, 0, 4);
    assert(node->Pointer_X == 20 && positions == 2 && releases == 0);
    SEND(1, 1, 4, 20, 30, 2, 5);
    SEND(1, 1, 8, 80, 90, 0, 6);
    SEND(1, 1, 9, 75, 85, 0, 6);
    SEND(1, 0, 4, 25, 30, 0, 6);
    assert(positions == 2 && presses == 1 && releases == 0);
    assert(node->TouchSnapshot.Sequence == 2);
    SEND(1, 1, 4, 25, 30, 1, 7);
    assert(node->Pointer_X == 25 && presses == 1 && releases == 0);
    SEND(1, 0, 4, 20, 30, 1, 8);
    assert(presses == 1 && releases == 1);
    cleanup(base, &hd);
}

static void touchpad(struct USBBase *base)
{
    U8 descriptor[] = {
        0x05,0x0d, 0x09,0x05, 0xa1,0x01, FINGER, FINGER, COUNT,
        0x05,0x09, 0x19,0x01, 0x29,0x03, 0x95,0x03, 0x81,0x02,
        0x05,0x0d, 0x85,0x02, 0x09,0x55, 0x09,0x59, 0x75,0x04, 0x95,0x02, 0x25,0x0f, 0xb1,0x02,
        0xc0
    };
    struct HIDData hd = {0};
    struct HID_ReportNode *node = setup(base, &hd, descriptor, sizeof(descriptor));
    struct USB2_HIDTouchFrame history[HID_TOUCH_HISTORY];
    node->TouchHistory = calloc(HID_TOUCH_HISTORY, sizeof(*node->TouchHistory));
    assert(node->TouchHistory);
    assert(hd.Layouts[2]->TouchMaximumOffset == 8 && hd.Layouts[2]->TouchMaximumSize == 4);
    motion_x = motion_y = scroll_x = scroll_y = 0;

    SEND(1, 4, 20, 20, 0, 0, 0, 0, 1, 1, 0, 0);
    assert(node->Buttons == 1 && motion_x == 0);
    SEND(1, 4, 30, 30, 0, 0, 0, 0, 1, 0, 1, 0);
    assert(node->Buttons == 1 && releases == 0 && motion_x > 0 && motion_y > 0);
    SEND(1, 4, 30, 30, 1, 8, 50, 50, 2, 0, 0, 1);
    assert(node->Buttons == 2 && releases == 1);
    SEND(1, 8, 50, 80, 1, 4, 30, 60, 2, 0, 0, 0);
    assert(node->Buttons == 0 && scroll_y > 0 && scroll_x == 0);
    assert(positions == 0 && node->TouchSnapshot.Sequence == 4);
    assert(HID_Touch_Snapshot(base, 5, history, sizeof(history), TRUE) == 4 * sizeof(*history));
    assert(history[0].Sequence == 1 && history[3].Sequence == 4);
    cleanup(base, &hd);
}

static void pen_null_axis(struct USBBase *base)
{
    U8 descriptor[] = {
        0x05,0x0d, 0x09,0x02, 0xa1,0x01, BYTE_FIELDS,
        0x09,0x32, 0x81,0x02,
        0x05,0x01, 0x09,0x30, 0x15,0x00, 0x25,0x7f, 0x81,0x42,
        0x09,0x31, 0x27,0xff,0xff,0xff,0xff, 0x75,0x20, 0x81,0x02, 0xc0
    };
    struct HIDData hd = { .ReportBuffer = descriptor, .ReportSize = sizeof(descriptor) };
    struct HID_ReportNode *node;
    assert(!Report_Parse(base, &hd));
    node = Header_Head(&hd.Reports);
    node->Pointer_Data = Tablet_Data;
    positions = 0;
    SEND(1, 0xff, 0, 0, 0, 0);
    assert(node->Tablet_InRange && positions == 0 && !node->Pointer_RangeX);
    SEND(1, 42, 0xff, 0xff, 0xff, 0xff);
    assert(positions == 1 && node->Pointer_X == 42);
    assert(node->Pointer_Y == 0x7fffffff && node->Pointer_RangeY == 0x80000000);
    SEND(1, 0xff, 0, 0, 0, 0);
    assert(node->Pointer_X == 42);
    cleanup(base, &hd);
}

static void gamepad_samples(struct USBBase *base)
{
    U8 descriptor[] = {
        0x05,0x01, 0x09,0x05, 0xa1,0x01,
        0x85,0x01, 0x05,0x09, 0x19,0x01, 0x29,0x04, BYTE_FIELDS,
        0x15,0x01, 0x25,0x04, 0x81,0x40,
        0x85,0x02, 0x05,0x01, 0x19,0x90, 0x29,0x93, BYTE_FIELDS, 0x95,0x04, 0x81,0x02,
        0x85,0x03, 0x05,0x0f, 0x09,0x92, 0xa1,0x02, 0x09,0xa0, BYTE_FIELDS, 0x81,0x02,
        0xc0, 0xc0
    };
    struct HIDData hd = { .ReportBuffer = descriptor, .ReportSize = sizeof(descriptor) };
    struct HID_ReportNode *node;
    assert(!Report_Parse(base, &hd));
    node = Header_Head(&hd.Reports);
    node->Pointer_Data = HID_Gamepad_Data;
    node->GamepadHat = -1;
    SEND(1, 0);
    assert(node->Gamepad.Sequence == 1 && node->Gamepad.Buttons == 0);
    SEND(1, 4);
    assert(node->Gamepad.Sequence == 2 && node->Gamepad.Buttons == 8);
    assert(hd.Layouts[3]->HasPIDState);
    assert(hd.Layouts[3]->PIDStateSize[USB2_PID_STATE_ENABLED] == 8);
    assert(hd.Layouts[3]->PIDStateOffset[USB2_PID_STATE_ENABLED] == 8);
    SEND(3, 1);
    assert(node->Gamepad.Sequence == 2);
    SEND(1, 0);
    SEND(1, 0);
    assert(node->Gamepad.Sequence == 4 && node->Gamepad.Buttons == 0);
    SEND(2, 1, 0, 1, 0);
    assert(node->Gamepad.Hat == 1);
    SEND(2, 0, 0, 0, 0);
    assert(node->Gamepad.Hat == -1);
    cleanup(base, &hd);
}

static U32 pid_io_calls;
static U32 pid_io_fail;

U32 HID_PID_Length(const struct HIDData *hd, U8 id, U8 type)
{
    const struct HID_ReportLayout *layout = hd->Layouts[id];
    U32 kind = type - USB2_HID_REPORT_INPUT;
    return layout && (layout->PIDTypes & (1U << kind)) ? (layout->Bits[kind] + 7) / 8 : 0;
}

U32 HID_PID_Control(struct USBBase *base, struct HIDData *hd, U8 id, U8 type, U8 read, U8 *data, U32 length)
{
    pid_io_calls++;
    assert(type == USB2_PID_FEATURE && length == 2);
    assert(read ? id == 3 : id == 2 && data[0] == 2);
    if (read)
    {
        data[0] = id;
        data[1] = 9;
    }
    return pid_io_calls != pid_io_fail;
}

static void pid_allocate(struct USBBase *base, struct HIDData *hd)
{
    union
    {
        struct USB2_PIDAllocate header;
        U8 bytes[sizeof(struct USB2_PIDAllocate) + 4];
    } request;
    struct HID_ReportNode unrelated = {0};
    struct HID_ReportNode *owner = hd->Layouts[3]->Owner[HID_Report_Feature];

    memset(&request, 0, sizeof(request));
    request.header.CreateID = 2;
    request.header.LoadID = 3;
    request.header.CreateLength = 2;
    request.header.LoadLength = 2;
    request.header.Data[0] = 2;

    hd->Layouts[3]->Owner[HID_Report_Feature] = &unrelated;
    assert(!HID_PID_Allocate(base, hd, &request.header, sizeof(request.bytes)));
    assert(pid_io_calls == 0);
    hd->Layouts[3]->Owner[HID_Report_Feature] = owner;

    pid_io_fail = 1;
    assert(!HID_PID_Allocate(base, hd, &request.header, sizeof(request.bytes)));
    assert(pid_io_calls == 1 && !request.header.Created);

    pid_io_calls = 0;
    pid_io_fail = 2;
    assert(!HID_PID_Allocate(base, hd, &request.header, sizeof(request.bytes)));
    assert(pid_io_calls == 2 && request.header.Created);

    pid_io_calls = 0;
    pid_io_fail = 0;
    request.header.Created = 0;
    assert(HID_PID_Allocate(base, hd, &request.header, sizeof(request.bytes)) == sizeof(request.bytes));
    assert(pid_io_calls == 2 && request.header.Created);
    assert(request.header.Data[2] == 3 && request.header.Data[3] == 9);
}

static void pid_descriptors(struct USBBase *base)
{
    U8 descriptor[] = {
        0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x05,0x0f,
        0x85,0x01, 0x09,0x66, 0xa1,0x02, 0x05,0x01, 0x09,0x30, BYTE_FIELDS, 0x91,0x02, 0xc0,
        0x85,0x02, 0x05,0x0f, 0x09,0xab, 0xa1,0x02, 0x09,0x26, BYTE_FIELDS, 0xb1,0x02, 0xc0,
        0x85,0x03, 0x09,0x89, 0xa1,0x02, 0x09,0x22, BYTE_FIELDS, 0xb1,0x02, 0xc0,
        0x85,0x04, 0x09,0x7d, 0xa1,0x02, 0x09,0x23, 0x09,0x7e,
        0x15,0x00, 0x25,0x64, 0x75,0x08, 0x95,0x02, 0xb1,0x82, 0xc0,
        0x85,0x05, 0x09,0x7d, 0xa1,0x02, 0x09,0x7e, BYTE_FIELDS, 0x91,0x02, 0xc0,
        0x85,0x06, 0x09,0x7f, 0xa1,0x02, 0x09,0x81, BYTE_FIELDS, 0xb1,0x02,
        0x09,0xa8, 0xa1,0x02, 0x09,0x73, BYTE_FIELDS, 0xb1,0x02, 0xc0, 0xc0,
        0x85,0x07, 0x09,0xab, 0x09,0x7d, 0xa1,0x02, 0x09,0x26, 0xb1,0x02, 0xc0,
        0x85,0x08, 0x09,0xab, 0xa1,0x02, 0x09,0x26, 0xb1,0x02, 0xc0,
        0x09,0xab, 0xa1,0x02, 0x09,0x26, 0xb1,0x02, 0xc0, 0xc0
    };
    U8 dangling_id[] = {
        0x05,0x01, 0x09,0x04, 0xa1,0x01, 0x09,0x30, BYTE_FIELDS, 0x81,0x02,
        0x05,0x0f, 0x09,0x7d, 0xa1,0x02, 0x09,0x7e, 0xb1,0x02, 0xc0, 0x85,0x01, 0xc0
    };
    struct HIDData hd = { .ReportBuffer = descriptor, .ReportSize = sizeof(descriptor) };
    struct HIDData mixed = { .ReportBuffer = dangling_id, .ReportSize = sizeof(dangling_id) };
    struct HID_PIDGainField *gain;

    assert(!Report_Parse(base, &hd));
    assert(hd.Layouts[1]->PIDSampleDefinition && !hd.Layouts[1]->PIDTypes);
    assert(hd.Layouts[2]->PIDRole[HID_Report_Feature] == USB2_PID_ROLE_CREATE_EFFECT);
    assert(hd.Layouts[3]->PIDRole[HID_Report_Feature] == USB2_PID_ROLE_BLOCK_LOAD);
    gain = &hd.Layouts[4]->PIDGain[HID_Report_Feature - HID_Report_Output];
    assert(gain->Offset == 16 && gain->Size == 8 && !gain->Ambiguous && gain->DataFields == 2);
    gain = &hd.Layouts[5]->PIDGain[HID_Report_Output - HID_Report_Output];
    assert(gain->Offset == 8 && gain->Size == 8 && !gain->Ambiguous && gain->DataFields == 1);
    assert(hd.Layouts[6]->PIDPoolOffset[USB2_PID_POOL_ROM_SIZE] == 8);
    assert(hd.Layouts[6]->PIDPoolOffset[USB2_PID_POOL_CONSTANT_SIZE] == 16);
    assert(!hd.Layouts[7]->PIDRole[HID_Report_Feature]);
    assert(hd.Layouts[8]->PIDRoleAmbiguous & (1U << HID_Report_Feature));
    assert(!HID_Raw_Length(&hd, 1, USB2_PID_OUTPUT, 1));
    pid_allocate(base, &hd);
    cleanup(base, &hd);

    assert(Report_Parse(base, &mixed));
    cleanup(base, &mixed);
}

static void ignored_collection(struct USBBase *base)
{
    U8 descriptor[] = {
        0x05,0x01, 0x09,0x05, 0xa1,0x01, BYTE_FIELDS,
        0x09,0x01, 0xa1,0x80, 0x09,0x30, 0x81,0x02, 0xc0,
        0x09,0x31, 0x81,0x02, 0xc0
    };
    struct HIDData hd = { .ReportBuffer = descriptor, .ReportSize = sizeof(descriptor) };
    struct HID_ReportNode *node;
    struct HID_BitNode *field;
    assert(!Report_Parse(base, &hd));
    node = Header_Head(&hd.Reports);
    field = Header_Head(&node->BitHeader);
    assert(field && field->BitOffset == 8 && !Node_Next(field));
    assert(Report_Get_Usage(field, 0, TRUE) == 0x00010031);
    assert(hd.Layouts[0]->Bits[HID_Report_Input] == 16);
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
    node.UsageID = HID_USAGE_TOUCH_SCREEN;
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
    touchpad(&base);
    pen_null_axis(&base);
    gamepad_samples(&base);
    pid_descriptors(&base);
    ignored_collection(&base);
    return 0;
}
"""


def main():
    public = (ROOT / "inc_Public/devices/usb2.h").read_text()
    pid = public[public.index("#define USB2_HID_REPORT_INPUT"):public.index("#define USB2_MSD_QUIRK_PREFER_BOT")]
    gamepads = public[public.index("#define USB2_GAMEPAD_AXES"):public.index("enum USB2_StackState")]
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "usb2_all.h").write_text("")
        harness = tmp / "touchscreen.c"
        harness.write_text(STUBS.replace("/* Public gamepad declarations */", pid + gamepads) + "\n" + "\n".join(
            (HID / f"{name}.c").read_text() for name in SOURCES
        ) + "\n" + TESTS)
        binary = tmp / "touchscreen"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c99", "-I", str(tmp),
                        "-I", str(HID), str(harness), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
    print("Touchscreen, touchpad, pen, gamepad, and report parser checks passed.")


if __name__ == "__main__":
    main()
