# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the SCO diagnostic's streaming packet framing on the host."""

import os
from pathlib import Path
import subprocess
import tempfile


source = (Path(__file__).resolve().parents[1] / "src/TestSCO.c").read_text()
framing = source[source.index("struct SCOTest"):source.index("static enum BTHCIResult")]
host = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef uint32_t ULONG;
typedef uint8_t UBYTE;

#define TRUE 1
#define IOERR_BADLENGTH -1
#define IOERR_ABORTED -2
#define BT_SCO_LOST_INTERVAL 0xffffU

struct BTSCOLink { uint16_t Handle; };
struct BTSCOWire {
    struct { void *Context; } HCI;
    int32_t (*PollEvent)(void *, const uint8_t **, uint32_t *);
};

static int32_t Poll(void *context, const uint8_t **data, uint32_t *length)
{
    static const uint8_t disconnect[] = {5, 4, 0, 0x34, 0x02, 0x13};
    *length = context ? sizeof(disconnect) : 0;
    *data = disconnect;
    return 0;
}
"""

checks = r"""
int main(void)
{
    struct BTSCOWire wire = {.PollEvent = Poll};
    struct SCOTest test = {.Link.Handle = 0x234, .Wire = &wire};
    uint16_t lengths[3];
    uint8_t data[3 * 20];

    assert(SendPCM(&test, data, lengths, 2, 17) == IOERR_BADLENGTH);
    assert(!SendPCM(&test, data, lengths, 2, 18));
    assert(data[2] == 32 && lengths[0] == 18 && lengths[1] == 17);
    assert(!SendPCM(&test, data, lengths, 3, 17));
    assert(data[0] == 0x34 && data[1] == 2 && data[2] == 48);
    assert(!data[17] && !data[34]);
    assert(lengths[0] == 17 && lengths[1] == 17 && lengths[2] == 17);
    assert(!ReadPackets(&test, data, lengths, 1, 17));
    assert(!test.Packets && test.Payload == 34);
    assert(!ReadPackets(&test, data + 17, lengths + 1, 2, 17));
    assert(test.Packets == 1 && test.Bytes == 48);

    assert(!ReadPackets(&test, data, lengths, 1, 17));
    lengths[1] = BT_SCO_LOST_INTERVAL;
    assert(!ReadPackets(&test, data + 17, lengths + 1, 2, 17));
    assert(test.Packets == 1 && test.Lost == 1 && !test.Payload);

    assert(!SendPCM(&test, data, lengths, 3, 20));
    assert(data[0] == 0x34 && data[20] == 0x34 && data[40] == 0x34);
    assert(data[2] == 16 && lengths[0] == 19 && lengths[2] == 19);

    uint8_t input[32] = {0};
    uint8_t output[32] = {0};
    for (unsigned int i = 0; i < sizeof(input); i++)
        input[i] = i + 1;
    test.Playback = input;
    test.PlaybackSize = sizeof(input);
    test.Recording = output;
    test.RecordingSize = sizeof(output);
    assert(!SendPCM(&test, data, lengths, 3, 17));
    assert(test.Played == sizeof(input) && data[3] == 1 && data[34] == 32 && !data[35]);
    assert(!SendPCM(&test, data, lengths, 2, 18));
    assert(!data[3] && !data[18]);

    test.Played = 0;
    assert(!SendPCM(&test, data, lengths, 2, 18));
    assert(!ReadPackets(&test, data, lengths, 1, 18) && !test.Recorded);
    assert(!ReadPackets(&test, data + 18, lengths + 1, 1, 18));
    assert(test.Recorded == sizeof(input) && !memcmp(input, output, sizeof(input)));

    test.Recorded = 0;
    data[1] |= 0x10;
    assert(!ReadPackets(&test, data, lengths, 2, 18) && !test.Recorded);
    data[1] &= 0x0f;
    test.RecordingSize = 30;
    assert(!ReadPackets(&test, data, lengths, 2, 18) && !test.Recorded);

    wire.HCI.Context = &test;
    lengths[0] = 0;
    assert(ReadPackets(&test, data, lengths, 1, 18) == IOERR_ABORTED);
    assert(test.Disconnected && test.Empty == 1);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    unit = directory / "sco_packets.c"
    binary = directory / "sco_packets"
    unit.write_text("\n".join([host, framing, checks]))
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(unit), "-o", str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
    print("SCO transmit and receive framing, interval loss, and peer disconnect passed.")
