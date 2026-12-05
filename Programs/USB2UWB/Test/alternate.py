# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the disabled high-speed RCI endpoint and operational alternate."""

import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
parser = (root / "Stack/Config/Parse_Parse.c").read_text()
driver = (root / "Drivers/UWB/src/Entry.c").read_text()
events = (root / "Drivers/UWB/src/Events.c").read_text()


def section(source, signature):
    start = source.index(signature)
    return source[start:source.index("\n// --", start)]


host = r"""
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef void *PTR;
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef int32_t S32;
typedef int8_t S8;
#define SEC_CODE
#define FALSE 0
#define TRUE 1
#define USBSPEED_High 3
#define DSCTYPE_Interface 4
#define DSCTYPE_EndPoint 5
#define USBCLASS_Wireless_Controller 0xe0
#define USB2_UWB_CLASS_SUBCLASS 1
#define USB2_UWB_CLASS_PROTOCOL 2
#define EPADR_Dir_In 0x80
#define EPADR_Dir_Number(x) ((x) & 15)
#define EPATT_Type_Mask 3
#define EPATT_Type_Interrupt 3
#define USB2Tag_Attr_ConfigSize 1
#define USB2Tag_EPRes_InterfaceNr 2
#define USB2Tag_EPRes_EndPointNr 3
#define USB2Tag_EPRes_EPType 4
#define USB2Tag_EPRes_AllowShortPackets 5
#define USB2Tag_EPRes_BufferSize 6
#define UWB_EVENT_BUFFER_SIZE 1024
#define TAG_END 0

struct USB2_Interface_Desc {
    U8 AlternateSetting, InterfaceClass, InterfaceSubClass, InterfaceProtocol;
};
struct USB2_EndPoint_Desc {
    U8 EndPointAddress, Attributes;
    U16 MaxPacketSize;
};
struct USB2_Register { U32 FKT_ID; };
struct USB2_DriverMessage {
    PTR ConfigDescriptors, Interface;
    struct USB2_Interface_Desc *InterfaceDescriptor;
};
struct USB2_EPResource {
    U32 EndPointMax, BufferSize;
    PTR Buffers[1], IORequests[1];
};
struct UWBController {
    struct USB2_Register *Registration;
    struct { U8 InterfaceNumber; } Info;
    struct USB2_EPResource *Events;
    struct {
        U32 (*USB2_Attr_Get)(U32, U32, U32 *, U32);
        S32 (*USB2_Ifc_SetAlt)(struct USB2_Register *, PTR, U32);
        struct USB2_EPResource *(*USB2_EPRes_ObtainTags)(
            struct USB2_Register *, int, int, int, int, ...);
        void (*USB2_EPRes_Release)(struct USB2_EPResource *);
    } *USB;
};

static U8 config[] = {
    9, 4, 2, 0, 1, 0xe0, 1, 2, 0,
    7, 5, 0x81, 3, 0, 0, 1,
    9, 4, 2, 1, 1, 0xe0, 1, 2, 0,
    7, 5, 0x82, 3, 0, 2, 1
};
static U32 selected, expected, unavailable, releases, failAltZero, badAltZero, changes;
static struct USB2_EPResource resource = {512, 1024, {config}, {config}};
static struct USB2_EPResource bad = {512, 1, {config}, {config}};
static U32 Size(U32 id, U32 tag, U32 *size, U32 bytes)
{
    assert(id == 3 && tag == USB2Tag_Attr_ConfigSize && bytes == sizeof(*size));
    *size = sizeof(config);
    return bytes;
}
static S32 SetAlt(struct USB2_Register *reg, PTR interface, U32 alt)
{
    assert(reg && interface && alt <= 1);
    changes++;
    if (alt && badAltZero)
        assert(releases == 1);
    if (!alt && failAltZero)
        return FALSE;
    selected = alt;
    return TRUE;
}
static struct USB2_EPResource *Obtain(struct USB2_Register *reg, int intTag, int interface,
                                    int epTag, int endpoint, ...)
{
    assert(reg && intTag == USB2Tag_EPRes_InterfaceNr && interface == 2);
    if (endpoint == 0x81 && badAltZero)
        return &bad;
    if (endpoint == (int)unavailable)
        return NULL;
    assert(epTag == USB2Tag_EPRes_EndPointNr && endpoint == (int)expected);
    return &resource;
}
static void Release(struct USB2_EPResource *ep)
{
    assert(ep == &resource || ep == &bad);
    releases++;
}
"""

checks = r"""
int main(void)
{
    struct USB2_Interface_Desc interface = {0, 0xe0, 1, 2};
    struct USB2_EndPoint_Desc endpoint = {0x81, 3, 0};
    struct USB2_Register reg = {3};
    struct USB2_DriverMessage msg = {config, &interface, &interface};
    struct UWBController controller = { .Registration = &reg, .Info.InterfaceNumber = 2 };
    __typeof__(*controller.USB) usb = { Size, SetAlt, Obtain, Release };
    controller.USB = &usb;

    U8 bundled[36] = {1, 0, 0, 0, 18, 0, [24] = 1, [25] = 32, [27] = 5,
                      [28] = 1, [31] = 0, [32] = 20, [34] = 6};
    assert(EventSize(bundled, sizeof(bundled)) == 24);
    assert(EventSize(bundled + 24, sizeof(bundled) - 24) == 7);
    assert(EventSize(bundled + 31, 5) == 5);
    assert(!EventSize(bundled, 23) && !EventSize(bundled + 24, 6));
    bundled[25] = 33;
    assert(EventSize(bundled + 24, 12) == 7);
    bundled[25] = 34;
    assert(EventSize(bundled + 24, 12) == 12);


    assert(IsIdleRCIEndPoint(USBSPEED_High, &interface, &endpoint));
    assert(!IsIdleRCIEndPoint(2, &interface, &endpoint));
    interface.InterfaceProtocol = 1;
    assert(!IsIdleRCIEndPoint(USBSPEED_High, &interface, &endpoint));
    interface.InterfaceProtocol = 2;
    endpoint.EndPointAddress = 1;
    assert(!IsIdleRCIEndPoint(USBSPEED_High, &interface, &endpoint));

    expected = 0x82;
    assert(OpenEvents(&controller, &msg) && selected == 1);
    selected = 0;
    config[13] = 64;
    expected = 0x81;
    assert(OpenEvents(&controller, &msg) && !selected);
    failAltZero = 1;
    expected = 0x82;
    controller.Events = NULL;
    assert(OpenEvents(&controller, &msg) && selected == 1);
    failAltZero = 0;
    unavailable = 0x81;
    expected = 0x82;
    controller.Events = NULL;
    assert(OpenEvents(&controller, &msg) && selected == 1);
    unavailable = 0;
    badAltZero = 1;
    controller.Events = NULL;
    selected = 0;
    changes = 0;
    assert(OpenEvents(&controller, &msg) && selected == 1 && changes == 2 && releases == 1);
    badAltZero = 0;
    failAltZero = 1;
    controller.Events = NULL;
    selected = 0;
    changes = 0;
    assert(OpenEvents(&controller, &msg) && selected == 1 && changes == 2);
    resource.BufferSize = 1;
    assert(!OpenEvents(&controller, &msg) && releases == 2 && !controller.Events);
    config[13] = 0;
    config[30] = 0;
    assert(!OpenEvents(&controller, &msg));
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    unit = directory / "alternate.c"
    binary = directory / "alternate"
    unit.write_text("\n".join([
        host,
        section(parser, "SEC_CODE static S32\nIsIdleRCIEndPoint("),
        section(driver, "static S32\nOpenEvents("),
        section(events, "static U32\nEventSize("),
        checks,
    ]))
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=gnu99", "-Wall", "-Wextra", "-Werror",
         str(unit), "-o", str(binary)], check=True,
    )
    subprocess.run([str(binary)], check=True)
    print("UWB disabled endpoint and operational alternate checks passed.")
