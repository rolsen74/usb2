# SPDX-License-Identifier: GPL-3.0-or-later
"""Test USB MCTP framing, message assembly, and endpoint reassignment on the host."""

import os
from pathlib import Path
import subprocess
import tempfile


SRC = Path(__file__).resolve().parents[1] / "src"


def section(file, signature):
    source = (SRC / file).read_text()
    start = source.index(signature)
    return source[start:source.index("\n// --", start)]


stubs = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
#define TRUE 1
#define FALSE 0
#define MCTP_UUID_SIZE 16
#define USB2_MCTP_MAX_MESSAGE 4096
#define MCTP_MESSAGE_UNIT 64U
#define MCTP_MESSAGE_EXPIRY 6000000U

#define SIGBREAKF_CTRL_C (1U << 12)
struct USB2_EPResource { U32 EndPointMax; };
static U32 writes[8], write_count;
static U64 monotonic = 1;

static U64 Legacy_MCTPNow(void) { return monotonic++; }
static S32 CheckSignal(U32 signal) { (void)signal; return 0; }
static S32 Legacy_BulkTransferIO(struct USB2_EPResource *resource, U8 *data,
    U32 size, S32 read, U32 timeout)
{
    assert(resource->EndPointMax && !read && timeout);
    assert(write_count < 8 && (size ? data != NULL : data == NULL));
    writes[write_count++] = size;
    return size;
}

struct MCTPIdentity {
    struct { U32 Controller; U8 Depth, IsPCI, Ports[7]; } Path;
    U32 Number;
    U16 Vendor, Product;
    U8 UUID[MCTP_UUID_SIZE];
};
struct MCTPLease {
    struct MCTPIdentity Identity;
    U64 Interface, Function, Reclaimed, CheckAt;
    U8 MissingChecks, Pooled;
};
struct MCTPLink {
    struct MCTPLink *Next;
    struct MCTPIdentity Identity;
    struct { U64 FKT_ID; } USBInterface;
    U64 Interface;
    U8 Current, PoolCount, PoolFirst;
    U32 RxOffset, RxSize, FrameSize, FrameUsed, MessageUsed;
    U8 Spanning, LegacyFrame, Drain, Aggregate, Destination;
    U8 Rx[8192], Frame[8191], Message[USB2_MCTP_MAX_MESSAGE];
    U64 MessageDeadline, TagUntil[8];
    U8 MessageComplete, MessageSource, MessageSequence, MessageTag, TagPeer[8];
};
struct MCTPOwner {
    struct MCTPLease Leases[255];
    struct MCTPLink *Links;
    U8 EID, Passive, Peer, Bridge, Discovered, First, Last;
};
static U8 MCTP_RouteReply(const struct MCTPOwner *owner, const struct MCTPLink *link,
    const U8 *packet, U32 size, U8 *reply)
{
    (void)owner; (void)link; (void)packet; (void)size; (void)reply;
    abort();
}
"""

header = (SRC / "MCTP.h").read_text()
constants = header[header.index("#define MCTP_USB_HEADER"):header.index("enum MCTPControlMode")]
production = [
    section("MCTP.c", "#define MCTP_DMTF_HIGH"),
    section("MCTP.c", "U32\nLegacy_MCTPFrameLength("),
    section("MCTP.c", "static S32\nValidFrames("),
    section("MCTP.c", "S32\nLegacy_MCTPValidFrames("),
    section("MCTP.c", "void\nLegacy_MCTPFrameHeader("),
    section("MCTP.c", "S32\nLegacy_MCTPWrite("),
    section("MCTPOwnerTransfer.c", "static const U8 *\nNextFrame("),
    section("MCTPMessages.c", "void\nMCTP_ReceiveMessage("),
    section("MCTPControl.c", "S32\nLegacy_MCTPIsNotify("),
    section("MCTPControl.c", "void\nLegacy_MCTPNotifyReply("),
    section("MCTPRespond.c", "#define MCTP_CC_INVALID_DATA"),
    section("MCTPRespond.c", "U8\nMCTP_Respond("),
    section("MCTPLease.c", "static S32\nSameIdentity("),
    section("MCTPLease.c", "static S32\nObserved("),
    section("MCTPLease.c", "S32\nMCTP_ReservePool("),
]

checks = r"""
static void header(U8 *packet, U32 length, U8 destination, U8 flags)
{
    Legacy_MCTPFrameHeader(packet, length);
    packet[4] = 1;
    packet[5] = destination;
    packet[6] = 21;
    packet[7] = flags;
}

int main(void)
{
    struct MCTPLink link = {0};
    struct MCTPOwner owner = {.EID = 10, .Passive = 1, .Peer = 20};
    U8 packet[8191] = {0};
    U8 reply[72];
    U8 bulk[16384] = {0};
    struct USB2_EPResource endpoint = {.EndPointMax = 64};
    U32 size;
    S32 legacy;

    assert(MCTP_RESOLVE_EID == 0x07 && MCTP_ALLOCATE_EIDS == 0x08 && MCTP_UPDATE_ROUTES == 0x09);
    header(packet, 512, 10, 0xc8);
    assert(Legacy_MCTPFrameLength(packet, FALSE) == 512);
    assert(Legacy_MCTPValidFrames(packet, 512, FALSE, &legacy) && !legacy);
    assert(!Legacy_MCTPValidFrames(packet, 511, FALSE, &legacy));

    header(packet, 44, 10, 0xc8);
    header(packet + 44, 128, 10, 0xc8);
    header(packet + 172, 128, 10, 0xc8);
    packet[2] = 1;
    assert(ValidFrames(packet, 300, TRUE));
    assert(Legacy_MCTPFrameLength(packet, TRUE) == 44);
    assert(Legacy_MCTPFrameLength(packet, FALSE) == 300);

    assert(Legacy_MCTPWrite(&endpoint, bulk, sizeof(bulk), 100, TRUE) == sizeof(bulk));
    assert(write_count == 3 && writes[0] == 8192 && writes[1] == 8192 && writes[2] == 0);
    write_count = 0;
    assert(Legacy_MCTPWrite(&endpoint, bulk, 8195, 100, TRUE) == 8195);
    assert(write_count == 2 && writes[0] == 8192 && writes[1] == 3);
    write_count = 0;
    assert(Legacy_MCTPWrite(&endpoint, bulk, 64, 100, FALSE) == 64);
    assert(write_count == 1 && writes[0] == 64);

    memset(packet, 0, sizeof(packet));
    header(packet, 8191, 10, 0xc8);
    link.Spanning = TRUE;
    header(link.Rx, 9, 10, 0xc8);
    memcpy(link.Rx + 9, packet, 8183);
    link.RxSize = 8192;
    assert(NextFrame(&link, &size) && size == 9);
    assert(!NextFrame(&link, &size) && link.FrameUsed == 8183);
    link.RxOffset = 0;
    link.RxSize = 8;
    memcpy(link.Rx, packet + 8183, 8);
    assert(NextFrame(&link, &size) && size == 8191);
    assert(link.RxOffset == 8 && !link.FrameUsed && !link.Drain);
    header(link.Rx, 9, 11, 0xc8);
    link.RxSize = 9;
    link.RxOffset = 0;
    assert(!NextFrame(&link, &size) && link.Drain);

    header(packet, 72, 10, 0x88);
    memset(packet + 8, 1, 64);
    MCTP_ReceiveMessage(&link, packet, 72, 1);
    assert(link.MessageUsed == 64 && !link.MessageComplete);
    header(packet, 9, 10, 0x68); /* EOM with the wrong sequence. */
    MCTP_ReceiveMessage(&link, packet, 9, 2);
    assert(!link.MessageUsed && !link.MessageComplete);
    header(packet, 72, 10, 0x88);
    MCTP_ReceiveMessage(&link, packet, 72, 3);
    memset(packet + 8, 2, 64);
    MCTP_ReceiveMessage(&link, packet, 72, 4); /* Replace the partial message. */
    header(packet, 9, 10, 0x58);
    MCTP_ReceiveMessage(&link, packet, 9, 5);
    assert(link.MessageComplete && link.MessageUsed == 65 && link.Message[0] == 2);

    header(packet, 13, 0, 0xc8);
    packet[8] = 0;
    packet[9] = MCTP_REQUEST;
    packet[10] = MCTP_SET_EID;
    packet[11] = 0;
    packet[12] = 30;
    assert(MCTP_Respond(&owner, &link, packet, 13, reply) == 15);
    assert(owner.EID == 30 && owner.Peer == 21 && reply[6] == 0 && !reply[11]);
    owner.Discovered = FALSE;
    packet[11] = 3;
    packet[12] = 0xff; /* Ignored for Set Discovered Flag. */
    assert(MCTP_Respond(&owner, &link, packet, 13, reply) == 15);
    assert(owner.Discovered && owner.EID == 30 && !reply[11]);
    owner.First = 40;
    owner.Last = 50;
    owner.Links = &link;
    link.Identity.Path.Depth = 1;
    link.Identity.UUID[0] = 1;
    link.Interface = 101;
    link.USBInterface.FKT_ID = 100;
    assert(MCTP_ReservePool(&owner, &link, 3));
    assert(link.PoolFirst == 40 && link.PoolCount == 3 && owner.Leases[41].Pooled);
    for (U32 eid = 40; eid <= 42; eid++) {
        owner.Leases[eid].CheckAt = 100;
        owner.Leases[eid].MissingChecks = 2;
    }
    link.Interface = 201;
    link.USBInterface.FKT_ID = 200;
    link.PoolCount = 0;
    assert(MCTP_ReservePool(&owner, &link, 3));
    assert(link.PoolFirst == 40 && owner.Leases[41].Interface == 201);
    assert(!owner.Leases[41].CheckAt && !owner.Leases[41].MissingChecks);

    puts("MCTP framing, reassembly, control and lease fixtures passed.");
    return 0;
}
"""

with tempfile.TemporaryDirectory() as directory:
    build = Path(directory)
    source = build / "mctp.c"
    binary = build / "mctp"
    source.write_text("\n".join([stubs, constants, *production, checks]))
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
         str(source), "-o", str(binary)],
        check=True,
    )
    subprocess.run([str(binary)], check=True)
