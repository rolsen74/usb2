# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise boot and numbered HID reports with host-side input.device stubs."""

import os
from pathlib import Path
import subprocess
import tempfile

files = ('HID_Hold_Input.c', 'Input_Raw_key.c', 'Keyboard_Locks.c', '__Keyboard__Keys.c', '__Boot_Keyboard_Data.c',
         'Report_Read_Value.c', 'Report_Get_Usage.c', '__Keyboard_Data.c', 'Media_Data.c')
prefix = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t U8;
typedef int16_t S16;
typedef uint16_t U16;
typedef int32_t S32;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int64_t S64;
#define TRUE 1
#define FALSE 0
#define SEC_CODE
#define SEC_RODATA
#define UNUSED __attribute__((unused))
#define MIN(x,y) ((x)<(y)?(x):(y))
#define IECLASS_RAWKEY 1
#define IECODE_UP_PREFIX 0x80
#define RAWKEY_MEDIA_STOP 0x72
#define HID_LED_NumLock 1
#define HID_LED_CapsLock 2
#define HID_LED_ScrollLock 4
#define USBHID_BOOTKBD_KEY_CAPSLOCK 0x39
#define USBHID_BOOTKBD_KEY_NUMLOCK 0x53
#define SIGBREAKF_CTRL_D 0x2000
enum { USB2_NUMLOCK_TOGGLE, USB2_NUMLOCK_ON, USB2_NUMLOCK_OFF };
enum { USB2_CAPSLOCK_TOGGLE, USB2_CAPSLOCK_IGNORE, USB2_CAPSLOCK_DOUBLE_TAP };
#define USBHID_BOOTKBD_MODF_LCTRL 0x01
#define USBHID_BOOTKBD_MODF_LSHIFT 0x02
#define USBHID_BOOTKBD_MODF_LALT 0x04
#define USBHID_BOOTKBD_MODF_LCOMMAND 0x08
#define USBHID_BOOTKBD_MODF_RCTRL 0x10
#define USBHID_BOOTKBD_MODF_RSHIFT 0x20
#define USBHID_BOOTKBD_MODF_RALT 0x40
#define USBHID_BOOTKBD_MODF_RCOMMAND 0x80
#define IEQUALIFIER_LSHIFT 1
#define IEQUALIFIER_RSHIFT 2
#define IEQUALIFIER_CAPSLOCK 4
#define IEQUALIFIER_CONTROL 8
#define IEQUALIFIER_LALT 16
#define IEQUALIFIER_RALT 32
#define IEQUALIFIER_LCOMMAND 64
#define IEQUALIFIER_RCOMMAND 128
#define IEQUALIFIER_NUMERICPAD 256
#define IEQUALIFIER_REPEAT 512
#define IND_ADDEVENT 24
#define TR_ADDREQUEST 1
#define TASK_NAME_ENTER(x) ((void)(x))
#define TASK_NAME_LEAVE() ((void)0)
#define MISC_COLDREBOOT() assert(0)
#define MISC_ICECOLDREBOOT() assert(0)
#define SEMAPHORE_OBTAIN(a) ((void)(a))
#define SEMAPHORE_RELEASE(a) ((void)(a))
#define IO_SEND(a) ((void)(a))
#define IO_STOP(a) ((void)(a))
#define MISC_GETINTUIPREFS(a,b) ((void)(a),(void)(b),0)
#define MEM_SET(ptr,value,len) memset(ptr,value,len)
#define MEM_COPY(src,dest,len) memcpy(dest,src,len)
#define Header_Head(header) (*(header))
#define Node_Next(node) ((node)->Next)
#define HID_Report_Input 0
struct InputEvent {
    void *ie_NextEvent;
    U16 ie_Class,ie_SubClass,ie_Code,ie_Qualifier;
    U8 ie_Prev1DownCode,ie_Prev1DownQual,ie_Prev2DownCode,ie_Prev2DownQual;
};
struct IOStdReq { int io_Command; void *io_Data; U32 io_Length; };
struct USB2_Node { struct USB2_Node *Next; void *un_Data; };
struct TimeVal { U32 Seconds,Microseconds; };
struct TimerIFace { void (*GetUpTime)(struct TimeVal *); };
struct IntuitionIFace { S32 (*DoubleClick)(U32, U32, U32, U32); };
struct ExecIFace {
    void (*Disable)(void);
    void (*Enable)(void);
    void (*Signal)(void *, U32);
};
struct USBBase {
    U32 usb_HID_Held[133], usb_HID_Qualifiers;
    U8 usb_HID_NumLock, usb_HID_NumLockMode, usb_HID_NumLockLive;
    U8 usb_HID_CapsLockMode, usb_HID_CapsLockLive;
    struct USB2_Node *usb_HID_Keyboards;
    struct ExecIFace *usb_IExec;
    struct TimerIFace *usb_ITimer;
    struct IntuitionIFace *usb_IIntuition;
    U16 usb_HID_Prev_Code[2],usb_HID_Prev_Qual[2];
    int usb_HID_Semaphore;
};
struct HID_ReportNode;
struct HID_ReportLayout { U8 Keys[32], HasMedia; U16 Media; struct HID_ReportNode *Owner[1]; };
struct HIDData { struct HID_ReportLayout *Layouts[256]; U8 NumberedInput; };
struct HID_UsageNode { struct HID_UsageNode *Next; U32 Min,Max; };
struct HID_BitNode {
    struct HID_BitNode *Next;
    U8 Keys[32];
    struct HID_UsageNode *UsageHeader;
    U32 ReportID, BitCount, BitSize, BitOffset, Flags;
    S64 MinLogical,MaxLogical;
};
struct HID_ReportNode {
    void *TaskAdr;
    struct InputEvent Input_Event;
    struct IOStdReq Input_IOReq;
    struct { struct TimeVal Time; struct IOStdReq Request; } Timer_IOReq;
    struct { struct TimeVal KeyRptDelay, KeyRptSpeed; } Prefs_Buffer;
    struct TimeVal Time_Repeat,Time_Thresh;
    struct TimeVal CapsLockTap;
    U32 Timer_Added,Running;
    S16 RawKeys[256],Keyboard_Repeat;
    U16 Keyboard_LEDs;
    U8 LED_Initialized;
    U8 Keys[32], CapsLockTapped;
    U16 Media;
    struct HIDData *HIDData;
    struct HID_BitNode *BitHeader;
};
struct RealRequest { struct { void *io_Data; U32 io_Length, io_Actual; } req_Public; };
static U32 volume_buttons;
static U32 volume_count;
static void HID_Media_Volume(struct USBBase *base, U32 pressed) {
    (void)base;
    volume_buttons = pressed;
    volume_count++;
}
void HID_Media_Data(struct USBBase *, struct HID_ReportNode *, struct RealRequest *);
struct USB2_BootKeyboard { U8 Modifier, Reserved, Keycode[6]; };
static struct InputEvent events[128];
static U32 event_count;
static U32 led_count;
static U16 last_leds;
static U32 now_us;
static U32 click_delay;
static void uptime(struct TimeVal *time) {
    *time = (struct TimeVal){ now_us / 1000000, now_us % 1000000 };
}
static S32 double_click(U32 start_s, U32 start_us, U32 end_s, U32 end_us) {
    U32 start = start_s * 1000000 + start_us;
    U32 end = end_s * 1000000 + end_us;
    assert(end >= start);
    return end - start <= click_delay;
}
static void IO_DO(struct IOStdReq *io) {
    assert(io->io_Command == IND_ADDEVENT);
    assert(io->io_Length == sizeof(struct InputEvent));
    assert(event_count < 128);
    events[event_count++] = *(struct InputEvent *)io->io_Data;
}
static void Input_Mouse_Scroll(struct USBBase *b, struct HID_ReportNode *n, S32 v, S32 horizontal) {
    (void)b; (void)n; (void)v; (void)horizontal;
}
static void USB_Send_LED(struct USBBase *b, struct HID_ReportNode *n, U16 leds) {
    (void)b; (void)n;
    last_leds = leds;
    led_count++;
}
#define USB2_KEYMAP_STORAGE static
#include "Drivers/HID/KeyboardMap.h"
'''
tests = r'''
static void expect(U16 code, U16 qual) {
    assert(event_count);
    if ((events[event_count-1].ie_Code != code) || (events[event_count-1].ie_Qualifier != qual))
        fprintf(stderr,"expected raw $%02x qualifiers $%04x, got $%02x $%04x\n",
            code, qual, events[event_count-1].ie_Code, events[event_count-1].ie_Qualifier);
    assert(events[event_count-1].ie_Code == code && events[event_count-1].ie_Qualifier == qual);
}
static void boot(struct USBBase *base, struct HID_ReportNode *node, U8 mods, U8 key) {
    struct USB2_BootKeyboard keys = { .Modifier = mods, .Keycode = { key } };
    struct RealRequest request = { .req_Public = { &keys, sizeof(keys), sizeof(keys) } };
    __Boot_Keyboard_Data(base,node,&request);
}
static void report(struct USBBase *base, struct HID_ReportNode *node, U8 id, U8 value) {
    U8 bytes[] = {id,value};
    struct RealRequest request = { .req_Public = { bytes, sizeof(bytes), sizeof(bytes) } };
    __Keyboard_Data(base,node,&request);
}
int main(void) {
    struct USBBase base = {0};
    struct HID_ReportNode node = {0};
    {
        struct USBBase rollover = {0};
        struct HID_ReportNode keys = {0};
        boot(&rollover,&keys,2,4);
        boot(&rollover,&keys,0,1);
        assert(!(rollover.usb_HID_Qualifiers & 1));
        assert(keys.Keys[0] & (1U << 4));
        boot(&rollover,&keys,0,0);
        assert(!(keys.Keys[0] & (1U << 4)));
        event_count = 0;
    }
    boot(&base,&node,0,0x2a);
    expect(0x41,0);
    boot(&base,&node,0,0);
    boot(&base,&node,10,0x08);
    expect(0x12,0x0041);
    boot(&base,&node,0,0);
    boot(&base,&node,0,0x53);
    expect(0x5a,0x0100);
    boot(&base,&node,0,0);
    expect(0xda,0x0100);
    boot(&base,&node,0,0x2a);
    expect(0x41,0);
    __Keyboard_Timer(&base,&node);
    expect(0x41,0x0200);
    boot(&base,&node,0,0);
    expect(0xc1,0);
    boot(&base,&node,8,0);
    boot(&base,&node,10,0x08);
    expect(0x12,0x0041);
    boot(&base,&node,0,0);
    boot(&base,&node,2,0);
    boot(&base,&node,10,0x08);
    expect(0x12,0x0041);
    boot(&base,&node,0,0);
    boot(&base,&node,0,0x60);
    expect(0x3e,0x0100);
    __Keyboard_Timer(&base,&node);
    expect(0x3e,0x0300);
    boot(&base,&node,0,0);
    expect(0xbe,0x0100);
    boot(&base,&node,0,0x53);
    boot(&base,&node,0,0);
    boot(&base,&node,0,0x60);
    expect(0x4c,0);
    boot(&base,&node,0,0);
    boot(&base,&node,0,0x58);
    expect(0x43,0x0100);
    boot(&base,&node,0,0);

    {
        struct USBBase fixed = {0};
        struct HID_ReportNode keyboard = { .Keyboard_LEDs = HID_LED_ScrollLock };
        U32 before = event_count;
        U32 led_before = led_count;

        HID_Set_NumLock(&fixed, USB2_NUMLOCK_ON, FALSE);
        HID_Keyboard_LockLEDs(&fixed, &keyboard);
        assert(led_count == led_before + 1 && last_leds == (HID_LED_ScrollLock | HID_LED_NumLock));
        boot(&fixed,&keyboard,0,0x53);
        boot(&fixed,&keyboard,0,0);
        assert(event_count == before && fixed.usb_HID_NumLock);
        boot(&fixed,&keyboard,0,0x60);
        expect(0x3e,0x0100);
        HID_Set_NumLock(&fixed, USB2_NUMLOCK_OFF, TRUE);
        HID_Keyboard_LockLEDs(&fixed, &keyboard);
        assert(led_count == led_before + 2 && last_leds == HID_LED_ScrollLock);
        HID_Set_NumLock(&fixed, USB2_NUMLOCK_ON, FALSE);
        assert(fixed.usb_HID_NumLockMode == USB2_NUMLOCK_OFF && !fixed.usb_HID_NumLock);
        boot(&fixed,&keyboard,0,0);
        expect(0xbe,0x0100);
        before = event_count;
        boot(&fixed,&keyboard,0,0x53);
        boot(&fixed,&keyboard,0,0);
        assert(event_count == before && !fixed.usb_HID_NumLock);
        boot(&fixed,&keyboard,0,0x60);
        expect(0x4c,0);
        boot(&fixed,&keyboard,0,0);
        HID_Set_NumLock(&fixed, USB2_NUMLOCK_TOGGLE, TRUE);
        boot(&fixed,&keyboard,0,0x53);
        expect(0x5a,0x0100);
        assert(fixed.usb_HID_NumLock);
        boot(&fixed,&keyboard,0,0);
    }

    {
        struct USBBase fixed = {0};
        struct HID_ReportNode keyboard = {0};
        U32 before;

        boot(&fixed,&keyboard,0,0x39);
        expect(0x62,IEQUALIFIER_CAPSLOCK);
        assert(last_leds == HID_LED_CapsLock);
        HID_Set_CapsLock(&fixed, USB2_CAPSLOCK_IGNORE, TRUE);
        HID_Keyboard_LockLEDs(&fixed, &keyboard);
        assert(!(fixed.usb_HID_Qualifiers & IEQUALIFIER_CAPSLOCK) && last_leds == 0);
        boot(&fixed,&keyboard,0,0);
        expect(0xe2,0);
        HID_Set_CapsLock(&fixed, USB2_CAPSLOCK_TOGGLE, FALSE);
        before = event_count;
        boot(&fixed,&keyboard,0,0x39);
        boot(&fixed,&keyboard,0,0x39);
        boot(&fixed,&keyboard,0,0);
        assert(event_count == before && !(fixed.usb_HID_Qualifiers & IEQUALIFIER_CAPSLOCK));
        boot(&fixed,&keyboard,0,4);
        expect(0x20,0);
        boot(&fixed,&keyboard,0,0);
        HID_Set_CapsLock(&fixed, USB2_CAPSLOCK_TOGGLE, TRUE);
        boot(&fixed,&keyboard,0,0x39);
        boot(&fixed,&keyboard,0,0);
        boot(&fixed,&keyboard,0,4);
        expect(0x20,IEQUALIFIER_CAPSLOCK);
    }

    {
        struct TimerIFace timer = { uptime };
        struct IntuitionIFace intuition = { double_click };
        struct USBBase fixed = { .usb_ITimer = &timer, .usb_IIntuition = &intuition };
        struct HID_ReportNode keyboard = {0}, other = {0};
        struct USB2_Node registered = { .un_Data = &keyboard };
        U32 before = event_count;
        U32 led_before = led_count;

        HID_Set_CapsLock(&fixed, USB2_CAPSLOCK_DOUBLE_TAP, FALSE);
        click_delay = 400000;
        now_us = 1900000;
        boot(&fixed,&keyboard,0,0x39);
        now_us += 50000;
        boot(&fixed,&keyboard,0,0x39);
        boot(&fixed,&keyboard,0,0);
        boot(&fixed,&other,0,0x39);
        boot(&fixed,&other,0,0);
        assert(event_count == before && led_count == led_before);

        now_us = 2100000;
        boot(&fixed,&keyboard,0,0x39);
        expect(0x62,IEQUALIFIER_CAPSLOCK);
        assert(led_count == led_before + 1 && last_leds == HID_LED_CapsLock);
        boot(&fixed,&keyboard,0,0);
        expect(0xe2,IEQUALIFIER_CAPSLOCK);

        now_us += 100000;
        boot(&fixed,&keyboard,0,0x39);
        expect(0x62,0);
        boot(&fixed,&keyboard,0,0);
        expect(0xe2,0);

        before = event_count;
        now_us += click_delay + 1;
        boot(&fixed,&keyboard,0,0x39);
        boot(&fixed,&keyboard,0,0);
        click_delay = 50000;
        now_us += 50001;
        boot(&fixed,&keyboard,0,0x39);
        boot(&fixed,&keyboard,0,0);
        assert(event_count == before);

        fixed.usb_HID_Keyboards = &registered;
        HID_Set_CapsLock(&fixed, USB2_CAPSLOCK_TOGGLE, TRUE);
        HID_Set_CapsLock(&fixed, USB2_CAPSLOCK_DOUBLE_TAP, TRUE);
        fixed.usb_HID_Keyboards = NULL;
        now_us += 10000;
        boot(&fixed,&keyboard,0,0x39);
        boot(&fixed,&keyboard,0,0);
        assert(event_count == before);

        now_us += 10000;
        boot(&fixed,&keyboard,0,0x39);
        expect(0x62,IEQUALIFIER_CAPSLOCK);
        boot(&fixed,&keyboard,0,0);
        expect(0xe2,IEQUALIFIER_CAPSLOCK);
    }

    {
        struct USBBase rollover = {0};
        struct HID_ReportNode input = {0};
        struct HID_ReportLayout layout = {.Owner = {&input}};
        struct HID_UsageNode modifier = {.Min=0x700e1,.Max=0x700e1};
        struct HID_UsageNode keys = {.Min=0x70000,.Max=0x700ff};
        struct HID_BitNode array = {.UsageHeader=&keys,.ReportID=1,.BitCount=1,
            .BitSize=8,.BitOffset=16,.MaxLogical=255};
        struct HID_BitNode shift = {.Next=&array,.UsageHeader=&modifier,.ReportID=1,.BitCount=1,
            .BitSize=1,.BitOffset=8,.Flags=2,.MaxLogical=1};
        struct HIDData report_hid = {.Layouts={[1]=&layout},.NumberedInput=1};
        U8 bytes[] = {1,1,4};
        struct RealRequest request = {.req_Public={bytes,sizeof(bytes),sizeof(bytes)}};

        input.BitHeader = &shift;
        input.HIDData = &report_hid;
        __Keyboard_Data(&rollover,&input,&request);
        bytes[1] = 0;
        bytes[2] = 1;
        __Keyboard_Data(&rollover,&input,&request);
        assert(!(rollover.usb_HID_Qualifiers & IEQUALIFIER_LSHIFT));
        assert(input.Keys[0] & (1U << 4));
        bytes[2] = 0;
        __Keyboard_Data(&rollover,&input,&request);
        assert(!(input.Keys[0] & (1U << 4)));
        event_count = 0;
    }

    struct HID_UsageNode modifier_range = { .Min=0x700e0, .Max=0x700e7 };
    struct HID_UsageNode key_range = { .Min=0x70000, .Max=0x700ff };
    struct HID_BitNode key_bits = {.UsageHeader=&key_range,.ReportID=2,.BitCount=1,
        .BitSize=8,.BitOffset=8,.MaxLogical=255};
    struct HID_BitNode modifier_bits = {.Next=&key_bits,.UsageHeader=&modifier_range,.ReportID=1,
        .BitCount=8,.BitSize=1,.BitOffset=8,.Flags=2,.MaxLogical=1};
    struct HID_ReportLayout modifiers = {.Owner={&node}}, keys={.Owner={&node}};
    struct HIDData hd = {.Layouts={[1]=&modifiers,[2]=&keys},.NumberedInput=1};
    node.BitHeader = &modifier_bits;
    node.HIDData = &hd;
    report(&base,&node,2,0x53);
    report(&base,&node,2,0);
    report(&base,&node,1,10);
    report(&base,&node,2,0x08);
    expect(0x12,0x0041);
    report(&base,&node,2,0);
    report(&base,&node,1,0);
    report(&base,&node,2,0x2a);
    expect(0x41,0);
    assert(base.usb_HID_Qualifiers == 0);
    report(&base,&node,2,0);
    report(&base,&node,2,0x53);
    report(&base,&node,2,0);
    report(&base,&node,1,10);
    report(&base,&node,2,0x08);
    expect(0x12,0x0041);
    report(&base,&node,2,0);
    report(&base,&node,1,0);
    report(&base,&node,2,0x2a);
    expect(0x41,0);
    {
        struct USBBase media_base = {0};
        struct HID_ReportNode consumer = {0};
        struct HIDData media_data = {.NumberedInput = 1};
        struct HID_ReportLayout layout = {.Owner = {&consumer}, .HasMedia = 1};
        struct HID_UsageNode usage = {.Min = 0xc00cd, .Max = 0xc00cd};
        struct HID_BitNode field = {.Flags = 2, .BitSize = 1, .BitCount = 1,
            .BitOffset = 8, .ReportID = 1, .UsageHeader = &usage, .MaxLogical = 1};
        U8 payload[2] = {1, 1};
        struct RealRequest request = {.req_Public = {.io_Data = payload, .io_Length = 2, .io_Actual = 2}};

        consumer.HIDData = &media_data;
        consumer.BitHeader = &field;
        media_data.Layouts[1] = &layout;
        event_count = 0;
        HID_Media_Data(&media_base, &consumer, &request);
        HID_Media_Data(&media_base, &consumer, &request);
        assert(event_count == 1 && events[0].ie_Code == 0x73);
        payload[1] = 0;
        HID_Media_Data(&media_base, &consumer, &request);
        assert(event_count == 2 && events[1].ie_Code == 0xf3);
        payload[1] = 1;
        HID_Media_Data(&media_base, &consumer, &request);
        HID_Media_Release(&media_base, &consumer);
        assert(event_count == 4 && events[3].ie_Code == 0xf3);
        usage.Min = usage.Max = 0xc00e9;
        payload[1] = 0;
        HID_Media_Data(&media_base, &consumer, &request);
        payload[1] = 1;
        HID_Media_Data(&media_base, &consumer, &request);
        HID_Media_Data(&media_base, &consumer, &request);
        assert(volume_count == 1 && volume_buttons == 2 && event_count == 4);
    }
    puts("Boot and numbered HID keyboard and media key checks passed.");
}
'''

def main():
    root = Path(__file__).resolve().parents[3]
    hid = root / "Drivers" / "HID"
    # The target-only includes are replaced by the host stubs above.
    sources = []
    for name in files:
        lines = (hid / name).read_text().splitlines()
        sources.append("\n".join(line for line in lines if not line.startswith("#include ")))

    with tempfile.TemporaryDirectory(prefix="usb2-hid-test-") as directory:
        fixture = Path(directory) / "keyboard_qualifiers.c"
        binary = Path(directory) / "keyboard_qualifiers"
        fixture.write_text("\n".join([prefix, *sources, tests]))
        subprocess.run(
            [
                os.environ.get("CC", "cc"), "-std=c99", "-O2", "-Wall", "-Wextra",
                "-Werror", "-Wno-unused-parameter", "-Wno-sign-compare",
                "-I", str(root), str(fixture), "-o", str(binary),
            ],
            check=True,
        )
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
