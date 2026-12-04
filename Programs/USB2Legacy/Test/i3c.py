#!/usr/bin/env python3
"""Exercise I3C frame boundaries, command encoding, and reply parsing on the host."""

import os
from pathlib import Path
import subprocess
import tempfile

SRC = Path(__file__).resolve().parents[1] / "src"


def section(file, signature):
    source = (SRC / file).read_text()
    start = source.index(signature)
    return source[start:source.index("\n// --", start)]


common = r"""
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
typedef U64 USB2_ID;
#define TRUE 1
#define FALSE 0
#define SIGBREAKF_CTRL_C 0
struct USB2_EPResource { U32 EndPointMax; };
static U64 Legacy_I3CNow(void) { return 1; }
static S32 CheckSignal(U32 signal) { (void)signal; return 0; }
static U32 lengths[4], calls;
static S32 Legacy_BulkTransferTimeout(struct USB2_EPResource *resource, U8 *data,
    U32 size, S32 read, U32 timeout)
{
    assert(resource->EndPointMax && read && timeout);
    assert(calls < 4 && lengths[calls] <= size);
    memset(data, 0x42, lengths[calls]);
    return lengths[calls++];
}
static S32 CreditAcknowledged(USB2_ID id, U8 address)
{
    (void)id;
    (void)address;
    return 1;
}
static S32 Receipt(USB2_ID id, U8 address, S32 pending, S32 operation)
{
    (void)id;
    (void)address;
    (void)pending;
    (void)operation;
    return 1;
}
"""

private = (SRC / "I3CPrivate.c").read_text()
private_types = private[private.index("#define I3C_TRANSFER_HEADER"):private.index("\n// --", private.index("struct I3CTransfer"))]
event_header = (SRC / "I3C.h").read_text()
event_type = event_header[event_header.index("struct I3CEvents"):event_header.index("struct I3CCapabilities")]
production = [
    section("I3C.c", "U32\nLegacy_I3CWord("),
    section("I3CPrivate.c", "U32\nLegacy_I3CDWord("),
    section("I3CPrivate.c", "void\nLegacy_I3CPutDWord("),
    section("I3CPrivate.c", "static U32\nAligned("),
    section("I3CBulk.c", "U32\nLegacy_I3CFrameCapacity("),
    section("I3CBulk.c", "S32\nLegacy_I3CReadFrame("),
    section("I3CEvents.c", "S32\nLegacy_I3CBulkEvent("),
    section("I3CPrivate.c", "static void\nEncode("),
    section("I3CPrivate.c", "static S32\nDecode("),
    section("I3CBulk.c", "static S32\nDrainFrame("),
]

checks = r"""
int main(void)
{
    struct USB2_EPResource in = {64};
    U8 bytes[128];
    U32 capacity = Legacy_I3CFrameCapacity(&in, 64);
    assert(capacity == 128);
    lengths[0] = 64;
    assert(Legacy_I3CReadFrame(&in, bytes, capacity, 100) == 64);
    calls = 0;
    lengths[0] = 128;
    lengths[1] = 32;
    lengths[2] = 4;
    assert(Legacy_I3CReadFrame(&in, bytes, capacity, 100) == -2);
    assert(calls == 2);
    assert(Legacy_I3CReadFrame(&in, bytes, capacity, 100) == 4);

    struct I3CTransfer transfer = {0};
    struct I3COperation *first = &transfer.Operations[0];
    struct I3COperation *second = &transfer.Operations[1];
    transfer.FirstID = 20;
    transfer.Count = 2;
    transfer.Rate = 3;
    first->Address = 0x25;
    first->Type = 2;
    first->Command = 0x8e07;
    first->Length = 1;
    first->Read = TRUE;
    second->Type = 3;
    memset(bytes, 0, sizeof(bytes));
    Encode(&transfer, bytes);
    assert(Legacy_I3CDWord(bytes + 4) == 20);
    assert(Legacy_I3CDWord(bytes + 8) == ((3U << 21) | 0x250a));
    assert(Legacy_I3CDWord(bytes + 12) == 0x8e07);
    assert(Legacy_I3CDWord(bytes + 16) == 1);
    assert(Legacy_I3CDWord(bytes + 28) == 3);

    first->Status = I3C_UNCONFIRMED;
    first->Data = bytes + 32;
    memset(bytes, 0, 24);
    Legacy_I3CPutDWord(bytes + 4, 20 | I3C_RESPONSE_ATTEMPTED);
    Legacy_I3CPutDWord(bytes + 8, 6U << 28);
    assert(Decode(&transfer, bytes, 16));
    assert(transfer.Completed == 0);
    Legacy_I3CPutDWord(bytes + 4, 20 | I3C_RESPONSE_ATTEMPTED | I3C_RESPONSE_DATA);
    Legacy_I3CPutDWord(bytes + 8, 2);
    bytes[16] = 1;
    bytes[17] = 2;
    assert(Decode(&transfer, bytes, 20));
    assert(first->Overflow && first->Actual == 1 && transfer.Completed == 1);
    U16 matched = 0;
    assert(DrainFrame(bytes, 20, 20, 2, &matched) && matched == 1);

    struct I3CEvents events = {0};
    memset(bytes, 0, 12);
    Legacy_I3CPutDWord(bytes, 1U | (1U << 16));
    Legacy_I3CPutDWord(bytes + 8, 0x25U | (1U << 13));
    assert(!Legacy_I3CBulkEvent(&events, bytes, 12));
    Legacy_I3CPutDWord(bytes, 1);
    Legacy_I3CPutDWord(bytes + 8, 0x25U | (1U << 14));
    bytes[4] = 0x99;
    assert(Legacy_I3CBulkEvent(&events, bytes, 12));
    assert(events.Sequence == 1 && events.Length == 1);
    Legacy_I3CPutDWord(bytes, 1U | (1U << 16));
    Legacy_I3CPutDWord(bytes + 8, 0x25U | (7U << 12));
    bytes[4] = 0x42;
    assert(Legacy_I3CBulkEvent(&events, bytes, 12));
    assert(events.Completed && events.CompletedPending && events.CompletedAddress == 0x25);
    assert(!events.Sequence && !events.Data);

    Legacy_I3CPutDWord(bytes, 0x103);
    Legacy_I3CPutDWord(bytes + 4, 0x020025);
    events.CreditAddress = 0x25;
    assert(Legacy_I3CBulkEvent(&events, bytes, 8) && events.CreditConfirmed);
    bytes[5] = 1;
    assert(!Legacy_I3CBulkEvent(&events, bytes, 8));
    return 0;
}
"""

with tempfile.TemporaryDirectory() as work:
    src = Path(work) / "i3c.c"
    exe = Path(work) / "i3c"
    src.write_text("\n".join([common, event_type, private_types,
                              "#define I3C_WIRE_CHUNK 16384U",
                              "#define I3C_EVENT_LIMIT 1048576U", *production, checks]))
    subprocess.run([os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=undefined", str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
