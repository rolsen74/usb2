# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise AMP HCI command routing and association fragments on the host."""

import os
from pathlib import Path
import subprocess
import tempfile


source = (Path(__file__).resolve().parents[1] / "src/AMP_Session.c").read_text()
reader = (Path(__file__).resolve().parents[1] / "src/AMP_Event.c").read_text()
reader = reader[reader.index("S32\nLegacy_AMPAttached("):]
session = source[source.index("#define AMP_COMMAND_SIZE"):source.index("S32\nLegacy_AMPSession(")]
legacy_main = (Path(__file__).resolve().parents[1] / "src/Main.c").read_text()
number = legacy_main[legacy_main.index("S32\nLegacy_Number("):]
number = number[:number.index("\n// --")]

stubs = r"""
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <ctype.h>
#include <errno.h>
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
struct USB2_Register { U32 Stack_MsgPort, Stack_MsgPortBit; struct USB2_EPResource *Res_Control; };
struct USB2_NotifyMessage { U32 nm_Command; };

static U32 kind, count, malformed, eventPending, firstFragment = 248;
static U32 pendingDisconnect, pendingComplete, controlFailed, failPhysicalSetup;
static U32 logicalSequence, logicalCase, bulkWrites, blockCase;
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

static struct USB2_IORequest controlIO;
static struct USB2_IORequest *Legacy_PrepareControl(struct USB2_Register *reg, U8 type, U8 code, U16 value,
    U16 index, U8 *data, U16 length, U32 timeout)
{
    assert(reg && type == 0x21 && code == 0x2b && !value && index == 3 && timeout == LEGACY_TIMEOUT);
    controlIO.io_Data = data;
    controlIO.io_Length = length;
    return &controlIO;
}

static S32 DoIO(struct USB2_IORequest *io)
{
    U8 *data = io->io_Data;
    U32 length = io->io_Length;
    assert(io == &controlIO);
    assert(length == data[2] + 3U && length <= sizeof(request));
    memcpy(request, data, length);
    count++;
    if (kind == 5) {
        logicalSequence = 0;
        if (data[0] == 0x63)
            assert(length == 11 && data[3] == 0x67 && data[4] == 0x81);
        if (data[0] == 0x38 || data[0] == 0x39)
            assert(length == 36 && data[3] == 7 && data[4] == 1 && data[20] == 1);
        if (data[0] == 0x3a)
            assert(length == 5 && !data[3] && !data[4]);
    }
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
    io->io_Actual = length;
    if (failPhysicalSetup && data[0] == 0x35) {
        io->io_Actual = 0;
        return -9;
    }
    if (controlFailed) {
        controlFailed = 0;
        io->io_Actual = 0;
        return -9;
    }
    return 0;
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
    if (kind == 5) {
        U32 step = logicalSequence++;
        if (request[0] == 0x66) {
            data[1] = 5;
            data[6] = 1;
            return 7;
        }
        if (request[0] == 0x0a && request[1] == 0x10) {
            if (step) {
                if (blockCase == 3) {
                    memcpy(data, (const U8[]){0x42, 3, 0, 7, 0x16}, 5);
                    return 5;
                }
                memcpy(data, (const U8[]){0x48, 9, 0, 0, 1, 0, 0, 1, 0, 2, 0}, 11);
                if (blockCase == 2)
                    data[9] = 3;
                return 11;
            }
            data[1] = 10;
            data[6] = 64;
            data[8] = 4;
            data[10] = blockCase == 1 ? 1 : 8;
            return 12;
        }
        if (request[0] == 0x63) {
            if (logicalCase == 5 && !step) {
                memcpy(data, (const U8[]){0x42, 3, 0, 7, 0x16}, 5);
                return 5;
            }
            data[1] = 4;
            return 6;
        }
        if (request[0] == 0x38 || request[0] == 0x39) {
            if (logicalCase == 6) {
                if (!step) {
                    memcpy(data, (const U8[]){0x42, 3, 0, 7, 0x16}, 5);
                    return 5;
                }
                assert(step == 1);
                memcpy(data, (const U8[]){0x0f, 4, 0, 1, request[0], 4}, 6);
                return 6;
            }
            if (logicalCase == 1 && step == 1) {
                memcpy(data, (const U8[]){0x46, 4, 0, 0, 0, 0x16}, 6);
                return 6;
            }
            if ((logicalCase != 1 && step == 0) || (logicalCase == 1 && step == 2)) {
                memcpy(data, (const U8[]){0x0f, 4, 0, 1, request[0], 4}, 6);
                if (logicalCase == 4)
                    waitTimeouts = 3;
                return 6;
            }
            if (logicalCase == 2) {
                memcpy(data, (const U8[]){0x42, 3, 0, 7, 0x13}, 5);
                return 5;
            }
            U8 flow = logicalCase == 0 && step == 1 ? 8 : 1;
            memcpy(data, (const U8[]){0x45, 5, 0, 0, 0, 7, flow}, 7);
            return 7;
        }
        if (request[0] == 0x37 && logicalCase == 4 && !step) {
            memcpy(data, (const U8[]){0x45, 5, 0, 0, 0, 7, 1}, 7);
            return 7;
        }
        if (!step || (request[0] == 0x37 && logicalCase == 4 && step == 1)) {
            memcpy(data, (const U8[]){0x0f, 4, 0, 1, request[0], 4}, 6);
            return 6;
        }
        if (request[0] == 0x3a) {
            memcpy(data, (const U8[]){0x46, 4, 0, 0, 0, 0x16}, 6);
            return 6;
        }
        assert(request[0] == 0x37);
        memcpy(data, (const U8[]){0x42, 3, 0, 7, 0x16}, 5);
        return 5;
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
            if (request[0] == 0x35 && failPhysicalSetup)
                data[2] = 0x0c;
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
    if (cancelOnWait == 1)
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

static S32 Legacy_BulkTransfer(struct USB2_EPResource *resource, U8 *data, U32 size, S32 read)
{
    assert(resource && !read && size == 9);
    assert(data[0] == 0 && data[1] == 0x30 && data[2] == 5 && data[3] == 0);
    bulkWrites++;
    if (blockCase == 4)
        waitTimeouts = 3;
    return size;
}

static S32 CheckIO(PTR io) { assert(io); return ioComplete; }
static S32 WaitIO(struct USB2_IORequest *io) { assert(ioComplete); return io->io_Error; }
static void AbortIO(PTR io) { assert(io); ioComplete = TRUE; abortCount++; }
static U32 Wait(U32 mask)
{
    assert(mask & SIGBREAKF_CTRL_C);
    if (cancelOnWait == 2)
        ioComplete = TRUE;
    return SIGBREAKF_CTRL_C;
}

static U8 bulkFrame[16] = {0, 0, 12, 0};
static U32 bulkOffset, bulkReadCalls, bulkSize = sizeof(bulkFrame), idleZLP;
static S32 Legacy_BulkTransferTimeout(struct USB2_EPResource *resource, U8 *data, U32 size, S32 read, U32 timeout)
{
    assert(resource && read && timeout && timeout <= LEGACY_TIMEOUT);
    bulkReadCalls++;
    now++;
    if (idleZLP) {
        idleZLP = 0;
        return 0;
    }
    U32 actual = MIN(size, bulkSize - bulkOffset);
    memcpy(data, bulkFrame + bulkOffset, actual);
    bulkOffset += actual;
    return actual;
}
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
    state.UsedHandles[0] = 0;
    count = 0;
    failPhysicalSetup = 1;
    assert(!StartPhysical(&state, 7, FALSE, "key.bin", (const U8[]){0x22, 0x33}, 2));
    assert(state.PhysicalProvisional && state.PendingOpcode == 0x0435 && count == 2);
    assert(StopPhysical(&state) && count == 2 && !state.PhysicalHandle && !state.PhysicalProvisional);
    failPhysicalSetup = 0;


    kind = 5;
    count = 0;
    state.PhysicalHandle = 7;
    state.EventMask[0] = 7;
    state.EventMask[1] = 0x80;

    U8 flows[32];
    memset(flows, 0xff, sizeof(flows));
    flows[0] = flows[1] = flows[16] = flows[17] = 1;
    assert(Save("flows.bin", flows, sizeof(flows)));
    assert(!StartLogical(&state, FALSE, "flows.bin") && !count);
    state.PhysicalReady = TRUE;
    state.PhysicalCompleteSeen = TRUE;
    state.RawLogical = TRUE;
    assert(!StartLogical(&state, FALSE, "flows.bin") && !count);
    state.RawLogical = FALSE;
    assert(!StartLogical(&state, FALSE, path) && !count);
    state.Queued[state.Count++] = (struct AMPEvent){.Length = 7, .Bytes = {0x45, 5, 0, 9, 0, 7, 1}};
    state.Queued[state.Count++] = (struct AMPEvent){.Length = 6, .Bytes = {0x46, 4, 0, 0, 0, 0x16}};
    assert(StartLogical(&state, FALSE, "flows.bin") && count == 2);
    assert(state.LogicalActive && state.LogicalHandle == 0 && state.Count == 3);
    assert(NextEvent(&state, 0x45, 0, &event) && event.Bytes[3] == 9);
    assert(NextEvent(&state, 0x45, 0, &event) && event.Bytes[6] == 8);
    char rawLink[] = "command raw-link.bin";
    char rawMask[] = "command raw-mask.bin";
    char rawMode[] = "command raw-mode.bin";
    assert(Save("raw-link.bin", (const U8[]){0x3a, 4, 2, 0, 0}, 5));
    assert(Save("raw-mask.bin", (const U8[]){0x63, 0x0c, 8, 0x67, 0, 0, 0, 0, 0, 0, 0}, 11));
    assert(Save("raw-mode.bin", (const U8[]){0x67, 0x0c, 1, 0}, 4));
    assert(!Operation(&state, rawLink, data) && !Operation(&state, rawMask, data) &&
           !Operation(&state, rawMode, data) && count == 2);
    assert(StopLogical(&state) && count == 3 && !state.LogicalActive && state.ManagedLogical);
    assert(NextEvent(&state, 0x46, 0, &event) && event.Bytes[5] == 0x16 && !state.Count);

    logicalCase = 1;
    assert(!StartLogical(&state, TRUE, "flows.bin") && count == 4);
    assert(state.LogicalActive && state.LogicalDisconnected && state.LogicalHandle == 0);
    assert(StopLogical(&state) && count == 4 && !state.Count);

    logicalCase = 2;
    assert(!StartLogical(&state, FALSE, "flows.bin") && count == 5 && state.PhysicalDisconnected);
    assert(StopPhysical(&state) && count == 5 && !state.PhysicalHandle && !state.LogicalPending);

    state.PhysicalHandle = 7;
    state.PhysicalReady = TRUE;
    state.PhysicalCompleteSeen = TRUE;
    state.EventMask[0] = 7;
    logicalCase = 3;
    assert(StartLogical(&state, TRUE, "flows.bin") && count == 7);
    assert(StopPhysical(&state) && count == 9 && !state.LogicalActive && !state.PhysicalHandle);

    state.PhysicalHandle = 7;
    state.PhysicalReady = TRUE;
    state.PhysicalCompleteSeen = TRUE;
    state.EventMask[0] = 7;
    logicalCase = 4;
    assert(!StartLogical(&state, FALSE, "flows.bin") && count == 11 && state.LogicalPending);
    assert(!state.PhysicalDisconnected && !state.LogicalActive);
    assert(StopPhysical(&state) && count == 12 && !state.PhysicalHandle && !state.LogicalPending);

    state.PhysicalHandle = 7;
    state.PhysicalReady = TRUE;
    state.PhysicalCompleteSeen = TRUE;
    state.EventMask[0] = 7;
    state.Output = &events;
    logicalCase = 3;
    assert(StartLogical(&state, FALSE, "flows.bin"));
    U8 acl[] = {0xaa, 0x2a, 5, 0, 1, 2, 3, 4, 5};
    U32 beforeBadACL = count;
    assert(!SendLogical(&state, acl, sizeof(acl)) && count == beforeBadACL && !bulkWrites);
    acl[1] = 0x3a;
    char managedSend[] = "logical-send acl.bin";
    char rawSend[] = "send acl.bin";
    char logicalStop[] = "logical-stop";
    assert(Save("acl.bin", acl, sizeof(acl)));
    assert(!Operation(&state, rawSend, data) && !bulkWrites);
    assert(Operation(&state, managedSend, data) && bulkWrites == 1);
    blockCase = 1;
    assert(!SendLogical(&state, acl, sizeof(acl)) && bulkWrites == 1);
    blockCase = 0;
    state.RawACLSent = TRUE;
    assert(!SendLogical(&state, acl, sizeof(acl)) && bulkWrites == 1);
    state.RawACLSent = FALSE;
    assert(SendLogical(&state, acl, sizeof(acl)) && bulkWrites == 2);
    blockCase = 2;
    assert(!SendLogical(&state, acl, sizeof(acl)) && bulkWrites == 3);
    blockCase = 4;
    assert(!SendLogical(&state, acl, sizeof(acl)) && bulkWrites == 4);
    blockCase = 3;
    assert(!SendLogical(&state, acl, sizeof(acl)) && bulkWrites == 5 && state.PhysicalDisconnected);
    assert(Operation(&state, logicalStop, data));
    assert(StopPhysical(&state));

    for (logicalCase = 5; logicalCase <= 6; logicalCase++) {
        state.PhysicalHandle = 7;
        state.PhysicalReady = TRUE;
        state.PhysicalCompleteSeen = TRUE;
        state.EventMask[0] = 7;
        count = 0;
        readCount = 0;
        assert(!StartLogical(&state, FALSE, "flows.bin") && state.PhysicalDisconnected);
        assert(count == logicalCase - 4 && readCount == logicalCase - 3);
        assert(StopPhysical(&state) && !state.PhysicalHandle);
    }

    kind = 5;
    logicalCase = 3;
    count = 0;
    state.PhysicalHandle = 7;
    state.PhysicalCompleteSeen = TRUE;
    state.Credits = 1;
    controlFailed = 1;
    assert(!StopPhysical(&state) && count == 1 && state.PendingOpcode == 0x0437 && !state.Credits);
    assert(StopPhysical(&state) && count == 1 && !state.PhysicalHandle && !state.PendingOpcode);
    state.PhysicalHandle = 7;
    state.PhysicalCompleteSeen = TRUE;
    cancelOnWait = 2;
    assert(!StopPhysical(&state) && count == 2 && state.PhysicalStopAccepted &&
           !state.PendingOpcode && state.EventInterrupted);
    cancelOnWait = 0;
    assert(StopPhysical(&state) && count == 2 && !state.PhysicalHandle);
    state.PhysicalHandle = 7;
    state.PhysicalCompleteSeen = TRUE;
    state.Closing = TRUE;
    controlFailed = 1;
    assert(StopPhysical(&state) && count == 3 && !state.PhysicalHandle && !state.PendingOpcode);
    state.Closing = FALSE;

    state.Input = &events;
    events.EndPointMax = 8;
    idleZLP = 1;
    assert(ReceiveACL(&state, data, 32) == 16 && bulkReadCalls == 3 && bulkOffset == 16);
    bulkOffset = 0;
    assert(ReceiveACL(&state, data, 15) < 0 && bulkOffset == 8);
    bulkOffset = 0;
    bulkSize = 12;
    assert(ReceiveACL(&state, data, 32) < 0 && bulkOffset == 12);
    events.EndPointMax = AMP_EVENT_SIZE;

    state.PhysicalHandle = 7;
    state.Count = AMP_EVENT_QUEUE;
    state.Closing = TRUE;
    for (U32 i = 0; i < state.Count; i++) {
        state.Queued[i].Length = 2;
        state.Queued[i].Bytes[0] = 0x01;
    }
    DropScriptEvents(&state);
    assert(!state.Count && KeepEvent(&state, &(struct AMPEvent){.Length = 2, .Bytes = {0x01, 0}}) && !state.Count);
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
    assert(!NextEvent(&state, 0x40, 0, &event) && readCount == 1 && state.EventDesynced);
    assert(!FinishCommand(&state, &event));
    state.EventDesynced = FALSE;

    readCount = 0;
    cancelOnWait = 1;
    assert(!NextEvent(&state, 0x40, 0, &event) && readCount == 1 && abortCount == 1);
    cancelOnWait = 0;
    eventPending = 0;
    assert(Attached(&state));
    readCount = 0;
    events.EndPointMax = 16;
    kind = 4;
    assert(Legacy_AMPReadEvent(&registration, &events, data, now + 100, &state.Detached, &state.EventInterrupted, &state.EventDesynced) == 256);
    assert(readCount == 16 && data[1] == 254);
    prematureZLP = 1;
    readCount = 0;
    assert(Legacy_AMPReadEvent(&registration, &events, data, now + 100, &state.Detached, &state.EventInterrupted, &state.EventDesynced) < 0);
    assert(readCount == 2 && !prematureZLP);
    stall = 1;
    assert(Legacy_AMPReadEvent(&registration, &events, data, now + 100, &state.Detached, &state.EventInterrupted, &state.EventDesynced) < 0);
    assert(!stall && destalls == 1);
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temporary:
    directory = Path(temporary)
    program = directory / "amp.c"
    binary = directory / "amp"
    program.write_text(stubs + reader + number + session + tests)
    subprocess.run(
        [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
         str(program), "-o", str(binary)],
        check=True,
    )
    subprocess.run([str(binary)], cwd=directory, check=True)
    print("AMP HCI command routing, association framing, and event queue checks passed.")
