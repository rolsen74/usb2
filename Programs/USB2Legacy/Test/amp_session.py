# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise AMP HCI command routing and association fragments on the host."""

import os
from pathlib import Path
import subprocess
import tempfile


source = (Path(__file__).resolve().parents[1] / "src/AMP_Session.c").read_text()
reader = (Path(__file__).resolve().parents[1] / "src/AMP_Event.c").read_text()
reader = reader[reader.index("S32\nLegacy_AMPAttached("):]
session = source[source.index("#define AMP_COMMAND_SIZE"):source.index("static char *\nArgument")]

stubs = r"""
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef void *PTR;
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
#define TRUE 1
#define FALSE 0
#define LEGACY_LIMIT 65535U
#define LEGACY_TIMEOUT 2000000U
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define REQTYPE_Write 0
#define REQTYPE_Class 32
#define REQTYPE_Interface 1
#define SIGBREAKF_CTRL_C (1U << 12)
#define USBNC_Detached 12
#define CMD_READ 2
#define USB2Err_Host_Timeout (-3)
#define USB2Err_Device_Detached (-4)
#define USB2Err_Host_Stall (-5)
#define AMP_EVENT_SIZE 257U

struct USB2_IORequest {
    S32 io_Error;
    U32 io_Command, io_Length, io_Actual, io_TimeOut;
    U8 *io_Data;
    U8 io_AllowShortPackets;
};
struct USB2_EPResource { struct USB2_IORequest *IORequests[1]; U32 MsgPortBit, EndPointMax; };
struct USB2_Register { U32 Stack_MsgPort, Stack_MsgPortBit; };
struct USB2_NotifyMessage { U32 nm_Command; };

static U32 kind, count, malformed, eventPending, firstFragment = 248;
static U32 pendingDisconnect, pendingComplete;
static U32 readCount, waitTimeouts, partialTimeout, cancelOnWait, abortCount;
static U32 readHandle, readLimit = 65535;
static U64 now = 1000000;
static S32 ioComplete;
static U8 request[258], frame[AMP_EVENT_SIZE];
static U32 frameOffset, frameSize, prematureZLP, stall, destalls;

static int TestTime(clockid_t clock, struct timespec *time)
{
    assert(clock == CLOCK_MONOTONIC);
    time->tv_sec = now / 1000000;
    time->tv_nsec = (now % 1000000) * 1000;
    return 0;
}

#define clock_gettime TestTime

static void *GetMsg(U32 port) { (void)port; return NULL; }
static void ReplyMsg(PTR message) { (void)message; }
static U32 CheckSignal(U32 mask) { (void)mask; return 0; }

static S32 Legacy_Control(struct USB2_Register *reg, U8 type, U8 code, U16 value,
    U16 index, U8 *data, U16 length)
{
    assert(reg && type == 0x21 && code == 0x2b && !value && index == 3);
    assert(length == data[2] + 3 && length <= sizeof(request));
    memcpy(request, data, length);
    count++;
    if (kind == 3) {
        if (count == 1)
            assert(length == 11 && data[0] == 0x63 && data[1] == 0x0c && data[3] == 7 && !data[4]);
        if (count == 2)
            assert(data[0] == 0x35 && data[1] == 0x04 && data[3] == 7 && data[4] == 2 &&
                   data[5] == 4 && data[6] == 0x66 && data[7] == 0x77);
        if (count == 3)
            assert(data[0] == 0x0b && data[1] == 0x14 && data[3] == 7 && data[6] == 2);
        if (count == 4)
            assert(data[0] == 0x37 && data[1] == 0x04 && data[3] == 7 && data[4] == 0x13);
    }
    if (kind == 2) {
        assert(data[0] == 0x0b && data[1] == 0x14 && data[3] == 7);
        if (count == 1) {
            assert(data[2] == 253 && data[4] == 0 && data[5] == 0 &&
                   data[6] == 250 && data[7] == 0 && data[8] == 0x44);
        } else {
            assert(data[2] == 7 && data[4] == 248 && data[5] == 0 &&
                   data[6] == 2 && data[7] == 0 && data[8] == 0x44);
        }
    }
    return length;
}

static S32 GenerateEvent(U8 *data, U32 capacity)
{
    U32 fragment;

    assert(capacity == 257);
    if (eventPending) {
        eventPending = 0;
        data[0] = 0x40;
        data[1] = 0;
        return 2;
    }
    memset(data, 0, capacity);
    data[0] = 0x0e;
    data[2] = 1;
    data[3] = request[0];
    data[4] = request[1];
    if (kind == 4) {
        data[1] = 254;
        return 256;
    }
    if (kind == 0) {
        assert(request[0] == 0x09 && request[1] == 0x14);
        data[1] = 34;
        data[26] = 250;
        return 36;
    }
    if (kind == 1) {
        assert(request[0] == 0x0a && request[1] == 0x14 && request[3] == readHandle);
        assert(request[4] == (count == 1 ? 0 : firstFragment));
        assert((U32)(request[6] | request[7] << 8) == readLimit);
        data[6] = readHandle;
        data[7] = count == 1 ? 250 : 250 - firstFragment + malformed;
        fragment = count == 1 ? firstFragment : 250 - firstFragment;
        data[1] = 7 + fragment;
        memset(data + 9, 0x44, fragment);
        return data[1] + 2;
    }
    if (kind == 3) {
        if (pendingComplete) {
            pendingComplete = 0;
            memcpy(data, (const U8[]){0x40, 2, 0x02, 7}, 4);
            return 4;
        }
        if (pendingDisconnect) {
            pendingDisconnect = 0;
            pendingComplete = 1;
            memcpy(data, (const U8[]){0x42, 3, 0, 7, 0x16}, 5);
            return 5;
        }
        if (request[1] == 4) {
            memcpy(data, (const U8[]){0x0f, 4, 0, 1, request[0], 4}, 6);
            pendingDisconnect = request[0] == 0x37;
            return 6;
        }
        if (request[0] == 0x63) {
            data[1] = 4;
            return 6;
        }
    }
    data[1] = 5;
    data[6] = 7;
    return 7;
}

static void SendIO(struct USB2_IORequest *io)
{
    assert(io->io_Command == CMD_READ && io->io_AllowShortPackets);
    readCount++;
    ioComplete = !cancelOnWait;
    if (waitTimeouts) {
        waitTimeouts--;
        io->io_Error = USB2Err_Host_Timeout;
        io->io_Actual = partialTimeout;
        now += io->io_TimeOut;
        return;
    }
    if (cancelOnWait)
        return;
    if (stall) {
        io->io_Error = USB2Err_Host_Stall;
        return;
    }
    io->io_Error = 0;
    if (prematureZLP && frameOffset == 16) {
        prematureZLP = 0;
        frameOffset = frameSize;
        io->io_Actual = 0;
        now++;
        return;
    }
    if (frameOffset == frameSize) {
        frameOffset = 0;
        frameSize = GenerateEvent(frame, sizeof(frame));
    }
    io->io_Actual = MIN(frameSize - frameOffset, io->io_Length);
    memcpy(io->io_Data, frame + frameOffset, io->io_Actual);
    frameOffset += io->io_Actual;
    now++;
}

static S32 USB2_EPRes_Destall(struct USB2_EPResource *resource)
{
    assert(resource != NULL && stall);
    stall = 0;
    destalls++;
    return TRUE;
}

static S32 CheckIO(PTR io) { assert(io); return ioComplete; }
static S32 WaitIO(struct USB2_IORequest *io) { assert(ioComplete); return io->io_Error; }
static void AbortIO(PTR io) { assert(io); ioComplete = TRUE; abortCount++; }
static U32 Wait(U32 mask) { assert(mask & SIGBREAKF_CTRL_C); return SIGBREAKF_CTRL_C; }
"""

tests = r"""
int main(void)
{
    struct USB2_Register registration = {0};
    struct USB2_IORequest io = {0};
    struct USB2_EPResource events = {{&io}, 1, AMP_EVENT_SIZE};
    struct AMPSession state = {.Registration = &registration, .Events = &events,
                              .Interface = 3, .Credits = 1, .WaitMS = 5120};
    struct AMPEvent event;
    U8 data[AMP_ACL_SIZE];
    const char *path = "assoc.bin";
    FILE *file;

    assert(GetLimits(&state) && state.MaxAssoc == 250);
    count = 0;
    kind = 1;
    eventPending = 1;
    assert(ReadAssoc(&state, 0, 65535, path, data));
    assert(count == 2 && state.Count == 1 && state.Queued[0].Bytes[0] == 0x40);
    assert(NextEvent(&state, 0x40, 0, &event) && event.Length == 2 && state.Count == 0);
    file = fopen(path, "rb");
    assert(file && fread(data, 1, sizeof(data), file) == 250 && data[249] == 0x44);
    fclose(file);

    readHandle = 7;
    readLimit = 250;
    firstFragment = 4;
    count = 0;
    assert(ReadAssoc(&state, 7, readLimit, path, data) && count == 2);

    count = 0;
    readLimit = 249;
    assert(!ReadAssoc(&state, 7, readLimit, path, data) && count == 1);
    readLimit = 250;
    count = 0;
    malformed = 1;
    assert(!ReadAssoc(&state, 7, readLimit, path, data));
    assert(count == 2);

    count = 0;
    kind = 2;
    U32 assocSize = Load(path, data, state.MaxAssoc);
    assert(assocSize == 250 && WriteAssoc(&state, 7, data, assocSize) && count == 2);
    assert(!Load(path, data, 249) && count == 2);

    kind = 3;
    count = 0;
    file = fopen("key.bin", "wb");
    assert(file && fwrite((const U8[]){4, 0x66, 0x77}, 1, 3, file) == 3 && !fclose(file));
    assert(StartPhysical(&state, 7, FALSE, "key.bin", (const U8[]){0x22, 0x33}, 2));
    assert(state.PhysicalHandle == 7 && count == 3);
    assert(StopPhysical(&state) && !state.PhysicalHandle && count == 4);
    assert(!StartPhysical(&state, 7, FALSE, "key.bin", (const U8[]){0x22, 0x33}, 2) && count == 4);

    state.PhysicalHandle = 7;
    state.Count = AMP_EVENT_QUEUE;
    state.Closing = TRUE;
    for (U32 i = 0; i < state.Count; i++) {
        state.Queued[i].Length = 2;
        state.Queued[i].Bytes[0] = 0x01;
    }
    DropScriptEvents(&state);
    assert(!state.Count && KeepEvent(&state, &(struct AMPEvent){2, {0x01, 0}}) && !state.Count);
    state.PhysicalHandle = 0;
    state.Closing = FALSE;

    eventPending = 1;
    waitTimeouts = 2;
    readCount = 0;
    assert(NextEvent(&state, 0x40, 0, &event) && readCount == 3);

    waitTimeouts = 10;
    readCount = 0;
    assert(!NextEvent(&state, 0x40, 0, &event) && readCount == 3);
    assert(io.io_TimeOut == 1120000);

    waitTimeouts = 1;
    partialTimeout = 1;
    readCount = 0;
    assert(!NextEvent(&state, 0x40, 0, &event) && readCount == 1);

    readCount = 0;
    cancelOnWait = 1;
    assert(!NextEvent(&state, 0x40, 0, &event) && readCount == 1 && abortCount == 1);
    cancelOnWait = 0;
    eventPending = 0;
    assert(Attached(&state));
    readCount = 0;
    events.EndPointMax = 16;
    kind = 4;
    assert(Legacy_AMPReadEvent(&registration, &events, data, now + 100, &state.Detached) == 256);
    assert(readCount == 16 && data[1] == 254);
    prematureZLP = 1;
    readCount = 0;
    assert(Legacy_AMPReadEvent(&registration, &events, data, now + 100, &state.Detached) < 0);
    assert(readCount == 2 && !prematureZLP);
    stall = 1;
    assert(Legacy_AMPReadEvent(&registration, &events, data, now + 100, &state.Detached) < 0);
    assert(!stall && destalls == 1);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    program = directory / "amp.c"
    binary = directory / "amp"
    program.write_text(stubs + reader + session + tests)
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
         str(program), "-o", str(binary)],
        check=True,
    )
    subprocess.run([str(binary)], cwd=directory, check=True)
    print("AMP HCI command routing, association framing, and event queue checks passed.")
