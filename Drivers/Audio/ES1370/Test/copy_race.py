# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise ES1370 write accounting when DMA reaches a block during its copy."""

import os
from pathlib import Path
import subprocess
import tempfile


DRIVER = Path(__file__).resolve().parents[1]
COMMON = DRIVER.parent / "Common" / "PCI"


STUBS = r"""
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t U8;
typedef int8_t S8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef int BOOL;
typedef void *PTR;
#define TRUE 1
#define FALSE 0
#define AUDIO_MAX_QUEUED_WRITES 3
#define IOERR_ABORTED -2
#define IOERR_OPENFAIL -1
#define IOERR_BADLENGTH -4
#define IOERR_UNITBUSY -6
#define AUDIO_ERR_SHORT_WRITE -43
#define CMD_WRITE 3
#define AUDIO_CMD_QUEUE_WRITE 0x8005
#define SIGBREAKF_CTRL_E (1u << 14)
#define IOF_QUICK 1
#define NT_MESSAGE 5
#define CACRF_ClearD 1
#define PCI_COMMAND 4
#define PCI_COMMAND_MASTER 4
struct Library { int unused; };
struct SignalSemaphore { int unused; };
struct Node { U32 ln_Type; };
struct Message { struct Node mn_Node; };
struct TimeVal { U32 Seconds, Microseconds; };
struct IOStdReq {
	struct Message io_Message;
	PTR io_Data;
	U32 io_Length, io_Actual, io_Offset, io_Command, io_Flags;
	S8 io_Error;
};
struct PCIDevice {
	void (*OutLong)(U32, U32);
	void (*WriteConfigWord)(U32, U16);
	U16 (*ReadConfigWord)(U32);
	U32 (*InLong)(U32);
};
struct ExecIFace {
	void (*ReplyMsg)(void *);
	void (*CopyMem)(const void *, void *, size_t);
	void (*CacheClearE)(void *, size_t, U32);
	void (*Signal)(void *, U32);
	void (*DebugPrintF)(const char *, ...);
};
struct TimerIFace { void (*GetUpTime)(struct TimeVal *); };

struct DOSIFace;
struct DeviceManagerInterface;
struct IORequest;
"""

TESTS = r"""
enum CopyRace { NO_RACE, CROSS_TAIL, HALT_FAILS, PARTIAL_PLAYBACK, STALE_CLOCK };

static U32 control;
static U32 fetch;
static U32 play;
static U32 clock_us;
static U32 reply_count;
static U32 tail;
static enum CopyRace race;
static U16 bus_command;
static struct IOStdReq *replies[12];

static void
Write(U32 reg, U32 value)
{
	switch (reg)
	{
	case ES_CONTROL:
		if (race != HALT_FAILS || value & ES_DAC2_ENABLE)
			control = value;
		break;
	case ES_DAC2_FRAME:
		assert(value == ES_RING_FRAMES - 1);
		fetch = play = 0;
		break;
	case ES_PAGE: assert(value == ES_PAGE_DAC); break;
	case ES_DAC2_ADDRESS: assert(value == 0x10000); break;
	case ES_DAC2_SAMPLES: assert(value == ES_RING_FRAMES - 1); break;
	case ES_SERIAL: assert(value == (ES_DAC2_STEREO16 | ES_DAC2_END_INCREMENT)); break;
	default: assert(0);
	}
}
static U32
Read(U32 reg)
{
	switch (reg)
	{
	case ES_CONTROL: return control;
	case ES_DAC2_FRAME: return (ES_RING_FRAMES - 1) | ((fetch / PCI_AUDIO_FRAME_BYTES) << 16);
	case ES_DAC2_SAMPLES: return (ES_RING_FRAMES - 1) | ((ES_RING_FRAMES - 1 - play / PCI_AUDIO_FRAME_BYTES) << 16);
	default: assert(0); return 0;
	}
}
static U16
ReadConfig(U32 reg)
{
	assert(reg == PCI_COMMAND);
	return bus_command;
}
static void
WriteConfig(U32 reg, U16 data)
{
	assert(reg == PCI_COMMAND);
	bus_command = data;
}
static void
Copy(const void *src, void *dst, size_t size)
{
	memcpy(dst, src, size);
	if (race != NO_RACE && (control & ES_DAC2_ENABLE))
	{
		fetch = (tail + ES_DMA_BURST_BYTES) & ES_RING_MASK;
		play = tail - (race == PARTIAL_PLAYBACK ? ES_DMA_BURST_BYTES : 0);
		if (race == STALE_CLOCK)
			clock_us += PCI_AUDIO_TIMEOUT_US;
	}
}
static void
Flush(void *target, size_t size, U32 flags)
{
	assert(target && size && flags == CACRF_ClearD);
}
static void
Signal(void *task, U32 sig)
{
	(void)task;
	assert(sig == PCI_AUDIO_WAKE);
}
static void
Reply(void *msg)
{
	replies[reply_count++] = msg;
}
static void
UpTime(struct TimeVal *t)
{
	t->Seconds = 0;
	t->Microseconds = clock_us;
}
static void
Debug(const char *msg, ...)
{
	assert(msg);
}

static struct PCIDevice device = {
	.OutLong = Write,
	.InLong = Read,
	.ReadConfigWord = ReadConfig,
	.WriteConfigWord = WriteConfig
};
static struct ExecIFace exec = {
	.ReplyMsg = Reply,
	.CopyMem = Copy,
	.CacheClearE = Flush,
	.Signal = Signal,
	.DebugPrintF = Debug
};
static struct TimerIFace timer = {UpTime};
static U32 dma[ES_RING_FRAMES];
static U8 pcm[4][PCI_AUDIO_BLOCK_BYTES];

static struct IOStdReq
Request(U8 *samples, U32 len, U32 cmd)
{
	return (struct IOStdReq) {
		.io_Data = samples, .io_Length = len, .io_Command = cmd, .io_Flags = IOF_QUICK
	};
}

static struct PCIAudioBase
Base(void)
{
	control = fetch = play = clock_us = reply_count = 0;
	race = NO_RACE;
	tail = PCI_AUDIO_BLOCK_BYTES;
	bus_command = PCI_COMMAND_MASTER;
	return (struct PCIAudioBase) {
		.Device = &device, .Exec = &exec, .Timer = &timer, .DMA = dma,
		.DMAAddress = 0x10000, .Rate = PCI_AUDIO_MIN_RATE
	};
}

static void
Queued(enum CopyRace scenario, BOOL wrap)
{
	struct PCIAudioBase base = Base();
	struct IOStdReq requests[3];
	for (U32 i = 0; i < 3; i++)
		requests[i] = Request(pcm[i], sizeof pcm[i], AUDIO_CMD_QUEUE_WRITE);
	assert(PCIAudio_Queue(&base, &requests[0]));
	PCIAudio_Poll(&base);
	assert(base.Started && base.Hardware.Published == 1);
	assert(!memcmp(dma, pcm[0], sizeof pcm[0]));

	if (wrap)
	{
		tail = ES_RING_BYTES - 16;
		base.Hardware.PlayCursor = tail - PCI_AUDIO_BLOCK_BYTES;
		base.Hardware.WriteCursor = tail;
	}

	PCIAudio_Submit(&base, &requests[1], 0, sizeof pcm[1]);
	PCIAudio_Submit(&base, &requests[2], 0, sizeof pcm[2]);
	play = tail - 128;
	fetch = tail - 64;
	clock_us = 1000;
	race = scenario;
	PCIAudio_Poll(&base);
	race = NO_RACE;
	assert(reply_count >= 2 && replies[0] == &requests[0] && replies[1] == &requests[1]);
	if (scenario == HALT_FAILS)
	{
		assert(base.Fault && !(bus_command & PCI_COMMAND_MASTER));
		assert(reply_count == 3 && !base.Count && replies[2] == &requests[2]);
		assert(requests[0].io_Error == AUDIO_ERR_SHORT_WRITE && requests[0].io_Actual == PCI_AUDIO_BLOCK_BYTES - 128);
		assert(requests[2].io_Error == AUDIO_ERR_SHORT_WRITE && !requests[2].io_Actual);
		return;
	}
	assert(reply_count == 2 && base.Count == 1 && !base.Fault && !base.Started);
	assert(requests[0].io_Error == (scenario == CROSS_TAIL ? 0 : AUDIO_ERR_SHORT_WRITE));
	assert(requests[0].io_Actual == PCI_AUDIO_BLOCK_BYTES - (scenario == PARTIAL_PLAYBACK ? 32 : scenario == STALE_CLOCK ? 128 : 0));
	assert(requests[1].io_Error == AUDIO_ERR_SHORT_WRITE && requests[1].io_Actual == 0);
	PCIAudio_Poll(&base);
	assert(base.Started && base.Hardware.Published == 1 && !memcmp(dma, pcm[2], sizeof pcm[2]));
	fetch = play = PCI_AUDIO_BLOCK_BYTES;
	clock_us += 1000;
	PCIAudio_Poll(&base);
	assert(reply_count == 3 && !base.Count && !base.Started);
	assert(replies[2] == &requests[2] && !requests[2].io_Error && requests[2].io_Actual == PCI_AUDIO_BLOCK_BYTES);
}

static void
Ordinary(void)
{
	struct PCIAudioBase base = Base();
	struct IOStdReq request = Request((U8 *) &pcm, sizeof pcm, CMD_WRITE);

	assert(PCIAudio_Queue(&base, &request));
	PCIAudio_Poll(&base);
	assert(base.Ordinary == &request && base.Hardware.Published == 3 && !reply_count);
	tail = 3 * PCI_AUDIO_BLOCK_BYTES;
	fetch = tail - 64;
	play = tail - 128;
	clock_us = 1000;
	race = CROSS_TAIL;
	PCIAudio_Poll(&base);
	assert(reply_count == 1 && replies[0] == &request);
	assert(request.io_Error == AUDIO_ERR_SHORT_WRITE && request.io_Actual == tail);
	assert(!base.Ordinary && !base.Count && !base.Started);
}

int
main(void)
{
	for (U32 i = 0; i < 4; i++)
		memset(pcm[i], i + 1, sizeof pcm[i]);

	Queued(CROSS_TAIL, FALSE);
	Queued(CROSS_TAIL, TRUE);
	Queued(HALT_FAILS, FALSE);
	Queued(PARTIAL_PLAYBACK, FALSE);
	Queued(STALE_CLOCK, FALSE);
	Ordinary();
	return 0;
}
"""


def main():
    playback = (DRIVER / "src" / "Playback.c").read_text()
    playback = playback.replace('"sync"', '""')
    queue = (COMMON / "Queue.c").read_text()
    common = (COMMON / "PCIAudio.h").read_text()

    sources = (
        (DRIVER / "src" / "Driver.h").read_text(),
        common,
        queue,
        playback,
    )
    driver_source = "\n".join(
        line for part in sources for line in part.splitlines()
        if not line.startswith("#include")
    )
    source = "\n".join((STUBS, driver_source, TESTS))

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        fixture = root / "copy_race.c"
        program = root / "copy_race"
        fixture.write_text(source)
        subprocess.run(
            [os.environ.get("CC", "cc"), "-O2", "-Wall", "-Wextra", "-Werror",
             str(fixture), "-o", str(program)],
            check=True,
        )
        subprocess.run([str(program)], check=True)
    print("ES1370 DMA copy recovery passed")


if __name__ == "__main__":
    main()
