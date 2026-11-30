# SPDX-License-Identifier: GPL-3.0-or-later
"""Check current record reads and formatting against a simulated console."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1] / "src"

STUBS = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef int32_t S32;
typedef int BOOL;
typedef void *PTR;
#define TRUE 1
#define FALSE 0
#define REQTYPE_Write 0
#define REQTYPE_Class 0x20
#define REQTYPE_Interface 1
#define CMD_READ 2
#define CMD_WRITE 3
#define SIGBREAKF_CTRL_C 1
#define LE_SWAP16(value) (value)
#define FPrintf fprintf
#define ErrorOutput() stderr
struct USB2_SetupData { U8 RequestType, RequestCode; U16 Value, Index, Length; };
struct USB2_IORequest {
    struct USB2_SetupData *io_SetupData;
    U32 io_SetupLength, io_Command, io_Length, io_Actual, io_TimeOut, io_AllowShortPackets;
    U8 *io_Data;
};
struct USB2_EPResource {
    struct USB2_SetupData *SetupData;
    struct USB2_IORequest **IORequests;
    U8 **Buffers;
};
struct USB2_Register { struct USB2_EPResource *Res_Control; };
#define CheckSignal(mask) 0

static U8 memory[65536];
static U16 address;
static U32 offset, control_count, block_count, input_count;
static U32 packet_size, change_on_read;
static BOOL short_reply;
static S32 DoIO(struct USB2_IORequest *io)
{
    const U8 *cmd = io->io_Data;
    assert(io->io_TimeOut > 0);
    if (io->io_Command == CMD_WRITE) {
        assert(io->io_SetupLength == sizeof(*io->io_SetupData));
        assert(io->io_SetupData->RequestType == 0x21);
        assert(io->io_SetupData->RequestCode == 0x09);
        assert(io->io_SetupData->Value == 0x0200);
        assert(io->io_SetupData->Index == 0);
        assert(io->io_SetupData->Length == 8 && io->io_Length == 8);
        assert(cmd[0] == 0xa1 && cmd[3] == 32 && !memcmp(cmd, cmd + 4, 4));
        address = (U16)((cmd[1] << 8) | cmd[2]);
        assert(address % 32 == 0);
        block_count += (address != 0);
        control_count++;
        offset = 0;
        io->io_Actual = 8;
    } else {
        assert(io->io_Command == CMD_READ);
        assert(io->io_AllowShortPackets && io->io_Length == 32 - offset);
        input_count++;
        io->io_Actual = short_reply ? 0 : packet_size;
        memcpy(io->io_Data, memory + address + offset, io->io_Actual);
        if (change_on_read && address != 0 && block_count == change_on_read && !offset)
            io->io_Data[0] ^= 1;
        offset += io->io_Actual;
    }
    return 0;
}
"""

TESTS = r"""
int main(void)
{
    struct USB2_SetupData setup;
    struct USB2_IORequest control = {0}, input = {0};
    struct USB2_IORequest *control_request = &control, *input_request = &input;
    U8 buffer[32];
    U8 *input_buffer = buffer;
    struct USB2_EPResource ctrl = { .SetupData = &setup, .IORequests = &control_request };
    struct USB2_EPResource intr = { .IORequests = &input_request, .Buffers = &input_buffer };
    struct USB2_Register reg = { .Res_Control = &ctrl };
    struct WeatherDevice device = { .Reg = &reg, .In = &intr };
    U8 record[WEATHER_SOLAR_SIZE];
    const U8 known[] = {
        1, 48, 0xd7, 0, 66, 5, 0x80, 0x9c, 0x27,
        20, 120, 0x10, 3, 14, 0, 0, 0xd2, 4, 0, 4
    };
    memory[16] = 5;
    memory[30] = 0x14;
    memory[31] = 1;
    memcpy(memory + 0x114, known, sizeof(known));
    packet_size = 8;
    assert(Weather_Read(&device, TRUE, record));
    assert(!memcmp(record, known, sizeof(known)));
    assert(control_count == 6 && input_count == 24);
    Weather_Print(record, TRUE);

    // A change between two passes requires a third complete snapshot.
    block_count = control_count = input_count = 0;
    change_on_read = 1;
    memory[30] = 0;
    memcpy(memory + 0x100, known, WEATHER_RECORD_SIZE);
    packet_size = 32;
    assert(Weather_Read(&device, FALSE, record));
    assert(!memcmp(record, known, WEATHER_RECORD_SIZE));
    assert(control_count == 6 && input_count == 6);

    // A bad current address or an empty reply must never publish a reading.
    memory[30] = 1;
    assert(!Weather_Read(&device, FALSE, record));
    memory[30] = 0;
    short_reply = TRUE;
    assert(!Weather_Read(&device, FALSE, record));
}
"""


def main():
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        (tmp / "proto").mkdir()
        for header in ("usb2.h", "dos.h", "exec.h"):
            (tmp / "proto" / header).touch()
        harness = tmp / "weather.c"
        harness.write_text(STUBS + "\n#include \"Weather.h\"\n" +
                           (ROOT / "Read.c").read_text() +
                           (ROOT / "Print.c").read_text() + TESTS)
        binary = tmp / "weather"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
                        "-I", str(tmp), "-I", str(ROOT), str(harness), "-o", str(binary)], check=True)
        result = subprocess.run([str(binary)], capture_output=True, text=True)
        result.check_returncode()
        for value in ("21.5 C", "-0.5 C", "1014.0 hPa", "37.6 m/s", "67.5 deg", "4.2 mm", "123.4 lux"):
            assert value in result.stdout, result.stdout
        assert "No stable weather record" in result.stderr
        assert "Weather reply failed" in result.stderr
    print("Weather block commands, split reads, stability, and sensor decoding passed.")


if __name__ == "__main__":
    main()
