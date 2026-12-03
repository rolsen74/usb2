# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the IPP response parsers against fragmented host fixtures."""

import os
from pathlib import Path
import subprocess
import tempfile


SOURCE = Path(__file__).resolve().parents[1] / "src"

STUBS = r"""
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

#define PTR void *
#define CMD_WRITE 3
#define CMD_READ 2
#define USB2Err_Host_Timeout (-5)
#define SIGBREAKF_CTRL_C (1U << 12)

struct USB2_IORequest {
    U32 io_Command, io_Length, io_Actual, io_TimeOut, io_AllowShortPackets, io_AddZeroPackets;
    S32 io_Error, done, retired;
    U8 *io_Data;
};

struct USB2_EPResource {
    const U8 *data;
    U32 size;
    U32 offset;
    U32 chunk;
    U32 EndPointMax, MsgPortBit;
    struct USB2_IORequest *IORequests[1];
};
static S32 Legacy_BulkTransferTimeout(struct USB2_EPResource *resource, U8 *data, U32 size, S32 read, U32 timeout)
{
    U32 length = resource->size - resource->offset;
    if (length > resource->chunk)
        length = resource->chunk;
    if (length > size)
        length = size;
    memcpy(data, resource->data + resource->offset, length);
    resource->offset += length;
    return length;
}
static struct USB2_IORequest *pending_in, *pending_out;
static U32 event;
static S32 final_chunk;

static S32 CheckIO(struct USB2_IORequest *io) { return io->done; }

static void SendIO(struct USB2_IORequest *io)
{
    io->done = 0;
    io->retired = 0;
    io->io_Error = 0;
    if (io->io_Command == CMD_READ)
        pending_in = io;
    else
        pending_out = io;
}

static S32 WaitIO(struct USB2_IORequest *io)
{
    assert(io->done);
    io->retired = 1;
    return io->io_Error;
}

static void AbortIO(struct USB2_IORequest *io)
{
    io->io_Error = -2;
    io->done = 1;
}

static U32 Wait(U32 mask)
{
    static const char *const packets[] = {
        "HTTP/1.",
        "1 100 Continue\r\n\r\nHTTP/1.1 4",
        "13 Content Too Large\r\nContent-Length: 0\r\n\r\n",
    };
    U32 length;
    if (final_chunk && event == 1)
    {
        pending_out->io_Actual = pending_out->io_Length;
        pending_out->done = 1;
        return mask & 2;
    }
    assert(event < 3 && pending_in && pending_out && !pending_out->done);
    if (final_chunk)
    {
        assert(event == 0);
        length = strlen("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
        memcpy(pending_in->io_Data, "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", length);
        pending_in->io_Actual = length;
        pending_in->done = 1;
        event++;
        return mask & 1;
    }
    length = strlen(packets[event]);
    assert(length <= pending_in->io_Length);
    memcpy(pending_in->io_Data, packets[event++], length);
    pending_in->io_Actual = length;
    pending_in->done = 1;
    return mask & 1;
}

"""

TESTS = r"""
const char *const IPP_OrientationNames[] = {"portrait", "landscape", "reverse-landscape", "reverse-portrait"};
S32 IPP_JobOptions(const struct IPPRequest *request) { return 0; }
const char *IPP_JobAction(U32 operation) { return NULL; }

#define HTTP_LENGTH "HTTP/1.1 200 OK\r\nContent-Type: application/ipp\r\nContent-Length: "
#define HTTP_CHUNKED "HTTP/1.1 200 OK\r\nContent-Type: application/ipp\r\nTransfer-Encoding: chunked\r\n\r\n"
#define REQUEST_HEADER "\x01\x01\x00\x00\x00\x00\x00\x01\x01"
#define IPP_OPERATION REQUEST_HEADER "\x47\x00\x12" "attributes-charset" "\x00\x05" "utf-8" \
    "\x48\x00\x1b" "attributes-natural-language" "\x00\x02" "en"
#define UNKNOWN_ID "\x12\x00\x06" "job-id" "\x00\x00"
#define JOB_ID "\x21\x00\x06" "job-id" "\x00\x04\x00\x00\x00\x07"
#define JOB_STATE "\x23\x00\x09" "job-state" "\x00\x04\x00\x00\x00\x03"

static void framed(const char *wire, U32 size, U32 capacity, S32 wanted, S32 clean)
{
    struct USB2_EPResource ep = {(const U8 *)wire, size, 0, 3};
    struct IPPReader reader = {0};
    U8 body[64];

    reader.Endpoint = &ep;
    assert(IPP_ReadResponse(&reader, body, capacity, 1) == wanted);
    assert(reader.Framed == clean);
    if (clean)
        assert(ep.offset == size);
}

static void describe(const char *body, U32 size, enum IPPOperation operation, enum IPPReply result)
{
    struct IPPRequest request = {0};

    request.Operation = operation;
    request.RequestID = 1;
    request.JobID = 7;
    assert(IPP_Describe((const U8 *)body, size, &request) == result);
}

#define FRAME(wire, cap, wanted, clean) framed(wire, sizeof(wire) - 1, cap, wanted, clean)
#define DESCRIBE(body, operation, result) describe(body, sizeof(body) - 1, operation, result)

static void early_reply(void)
{
    struct USB2_IORequest in_io = {0}, out_io = {0};
    struct USB2_EPResource in = {.EndPointMax = 64, .MsgPortBit = 1, .IORequests = {&in_io}};
    struct USB2_EPResource out = {.MsgPortBit = 2, .IORequests = {&out_io}};
    struct IPPReader reader = {.Endpoint = &in};
    U8 data[32] = {0};

    StartReply(&reader);
    assert(!SendChunk(&out, &reader, data, sizeof(data), 0));
    assert(reader.Touched && !reader.Pending && in_io.retired && out_io.retired && event == 3);
    assert(reader.End >= 12 && !memcmp(reader.Data, "HTTP/1.1 413", 12));

    event = 0;
    final_chunk = 1;
    memset(&reader, 0, sizeof(reader));
    reader.Endpoint = &in;
    StartReply(&reader);
    assert(SendChunk(&out, &reader, data, sizeof(data), 1));
    assert(reader.Touched && !reader.Pending && in_io.retired && out_io.retired && event == 1);
    assert(reader.End >= 12 && !memcmp(reader.Data, "HTTP/1.1 200", 12));
}

int main(void)
{
    early_reply();
    FRAME("HTTP/1.1 100 Continue\r\n\r\n" HTTP_LENGTH "10\r\n\r\n" REQUEST_HEADER "\x03", 64, 10, 1);
    FRAME(HTTP_LENGTH "16\r\n\r\n0123456789abcdef", 8, -1, 1);
    FRAME(HTTP_CHUNKED "8\r\n01234567\r\n8\r\n89abcdef\r\n0\r\n\r\n", 8, -1, 1);
    FRAME(HTTP_CHUNKED "8\r\n01234567x\r\n0\r\n\r\n", 8, -1, 0);
    DESCRIBE(IPP_OPERATION "\x03", IPP_GET_JOBS, IPP_REPLY_OK);
    DESCRIBE(IPP_OPERATION "\x03", IPP_GET_JOB_ATTRIBUTES, IPP_REPLY_INVALID);
    DESCRIBE(IPP_OPERATION "\x03", IPP_GET_PRINTER_ATTRIBUTES, IPP_REPLY_INVALID);
    DESCRIBE(IPP_OPERATION "\x02" UNKNOWN_ID JOB_STATE "\x03", IPP_PRINT_JOB, IPP_REPLY_INVALID);
    DESCRIBE(IPP_OPERATION "\x02" JOB_ID JOB_STATE "\x03", IPP_PRINT_JOB, IPP_REPLY_OK);
}
"""


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "Legacy.h").write_text(STUBS)
        (tmp / "IPP.h").write_text((SOURCE / "IPP.h").read_text())
        fixtures = tmp / "fixtures.c"
        sender = (SOURCE / "IPP.c").read_text()
        sender = sender[sender.index("static void\nStartReply("):sender.index("static S32\nSend(")]
        fixtures.write_text('#include "IPP.h"\n' + sender + TESTS)
        for name in ("IPPResponse.c", "IPPAttributes.c"):
            (tmp / name).write_text((SOURCE / name).read_text())
        binary = tmp / "ipp"
        subprocess.run(
            [os.environ.get("CC", "cc"), "-std=c99", "-D_POSIX_C_SOURCE=200809L", str(fixtures),
             str(tmp / "IPPResponse.c"), str(tmp / "IPPAttributes.c"), "-o", str(binary)],
            check=True,
        )
        subprocess.run([str(binary)], check=True)
    print("IPP response framing and job metadata checks passed.")


if __name__ == "__main__":
    main()
