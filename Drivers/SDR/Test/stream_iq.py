# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the production SDR stream and shutdown with host-side USB stubs."""

import os
from pathlib import Path
import subprocess
import tempfile


STUBS = r'''
#include <assert.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t U8;
typedef uint32_t U32;
typedef int32_t S32;
typedef void *PTR;
#define TRUE 1
#define FALSE 0
#define RETURN_OK 0
#define RETURN_WARN 5
#define RETURN_FAIL 20
#define USB2Err_Host_Stall -10
#define CMD_READ 2
#define SIGBREAKF_CTRL_C 0x1000
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))

#define SDR_FM_DECIMATION 4
#define SDR_MIN_HZ 25000000
#define SDR_MAX_HZ 1700000000
#define SDR_MIN_SAMPLE_RATE 1024000
#define SDR_MAX_SAMPLE_RATE 2400000
#define SDR_R820T_ADDRESS 0x34
#define USB2Tag_Attr_Speed 1
#define USBSPEED_High 3
#define TAG_END 0
typedef uint64_t U64;
struct SDRTuning { U32 Frequency, SampleRate, Bandwidth; S32 Gain, PPM; U8 TunerAddress; };
typedef S32 (*SDR_IQSink)(PTR,const U8 *,U32);
struct SDRIQStatus {const char *Failure; U32 RepeatedBytes; S32 USBError; U32 Actual,Wanted;};
static void *AllocVecTags(size_t n,int tag) { assert(!tag); return malloc(n); }
#define FreeVec free
static U32 USB2_Attr_Get(U32 id,int tag,U32 *speed,U32 size) {
    assert(id==1&&tag==USB2Tag_Attr_Speed&&size==sizeof(*speed));
    *speed=USBSPEED_High;
    return size;
}

struct USB2_IORequest { U8 *io_Data; U32 io_Length,io_Actual,io_TimeOut; S32 io_Command,io_AllowShortPackets; int pending,done,error; U32 position; };
struct USB2_EPResource {struct USB2_IORequest **IORequests; U32 MsgPortBit, EndPointMax;};
struct USB2_Register {struct USB2_EPResource *Res_Control; U32 Stack_MsgPortBit,FKT_ID;};
static struct USB2_IORequest requests[2];
static struct USB2_IORequest *slots[] = {&requests[0], &requests[1]};
static struct USB2_EPResource bulkres={slots,2,512}, control;
static struct USB2_Register receiver_reg={&control,4,1};
static U32 delivered;
static U32 goal, wire_goal, queued, completed;
static int submits, waiting, signaled, aborted, reaped, released, destalled, opened, fifo, fail_fifo;
static int interrupt, detach, stall, short_read, exit_stall;
static U32 final_actual;
static int starts, restart_clears, repeat_stall, fail_clear;
static int repeated_payload;
static U8 sample_at(U32 position) {
    if (repeated_payload) position%=3760;
    position^=position>>16;
    position*=0x7feb352dU;
    position^=position>>15;
    return position>>8;
}
static void Printf(const char *s, ...) { assert(s); }
static struct USB2_EPResource *SDR_OpenIQ(struct USB2_Register *r,U8 e,const struct SDRTuning *tuning,U32 n)
{
    assert(r==&receiver_reg && e==0x81 && tuning->Frequency==99500000 && n==2);
    ++opened;
    return &bulkres;
}
static void SendIO(struct USB2_IORequest *req)
{
    assert(fifo && !req->pending && req->io_Data && req->io_Length);
    assert(req->io_Length <= 65536 && (!goal || req->io_Length <= wire_goal-queued));
    assert(req->io_Length % bulkres.EndPointMax == 0);
    assert(req->io_AllowShortPackets == (goal && queued+req->io_Length > goal));
    assert(req->io_TimeOut && req->io_Command==CMD_READ);
    req->pending=1;req->done=0;req->error=0;req->io_Actual=0;
    req->position=queued;
    queued+=req->io_Length;
    ++submits;
}
static int CheckIO(struct USB2_IORequest *req) { assert(req->pending); return req->done; }
static void AbortIO(struct USB2_IORequest *req)
{
    assert(req->pending && !req->done);
    req->done=1; req->error=-1;
    ++aborted;
}
static S32 WaitIO(struct USB2_IORequest *req)
{
    assert(req->pending && req->done);
    ++reaped;
    req->pending=0;
    return req->error;
}
static U32 Wait(U32 mask)
{
    assert((mask & (2|4|SIGBREAKF_CTRL_C)) == (2|4|SIGBREAKF_CTRL_C));
    ++waiting;
    if (interrupt && waiting == interrupt) {
        if (exit_stall) {
            for (int i=0;i<2;i++) if (requests[i].pending && !requests[i].done) {
                requests[i].done=1;requests[i].error=USB2Err_Host_Stall;
                break;
            }
        }
        return SIGBREAKF_CTRL_C;
    }
    if (detach && waiting == detach) { signaled=1; return 4; }
    for (int i=0;i<2;i++) {
        struct USB2_IORequest *r=&requests[i];
        if (!r->pending || r->done || r->position!=completed) continue;
        r->done=1;
        if ((stall && waiting==stall) || (repeat_stall && waiting==2)) r->error=USB2Err_Host_Stall;
        else if (short_read && waiting==short_read) r->io_Actual=r->io_Length-2;
        else {
            r->io_Actual=(r->io_AllowShortPackets && final_actual)?final_actual:r->io_Length;
            for(U32 j=0;j<r->io_Actual;j++) r->io_Data[j]=sample_at(completed+j);
        }
        completed+=r->io_Actual;
        return 2;
    }
    abort();
}
static S32 CheckSignal(U32 mask) { assert(mask==SIGBREAKF_CTRL_C); return 0; }
static S32 SDR_ReceiverDetached(struct USB2_Register *r) { assert(r==&receiver_reg); return signaled; }
static S32 SDR_HoldFIFO(struct USB2_EPResource *c,S32 reset)
{
    assert(c==&control);
    assert(!requests[0].pending && !requests[1].pending);
    if (!reset) {
        ++starts;
        if (fail_fifo) return fail_fifo;
        queued=completed=0;
        fifo=1;
        return 0;
    }
    fifo=0;
    return 0;
}
static S32 USB2_EPRes_Destall(struct USB2_EPResource *b)
{
    assert(b==&bulkres && !requests[0].pending && !requests[1].pending);
    if (fifo) {
        assert(!delivered);
        ++restart_clears;
        if (fail_clear) return 0;
    }
    ++destalled;
    return 1;
}
static S32 SDR_SetI2CGate(struct USB2_EPResource *c,S32 set) { assert(c==&control && (set==0||set==1)); return 0; }
static S32 SDR_R820T_Standby(struct USB2_EPResource *c,U8 addr) { assert(c==&control && addr==0x34); return 1; }
static S32 SDR_PowerOff(struct USB2_EPResource *c) { assert(c==&control); return 0; }
static void USB2_EPRes_Release(struct USB2_EPResource *b)
{
    assert(b==&bulkres && !requests[0].pending && !requests[1].pending && !requests[0].io_Data && !requests[1].io_Data && !fifo);
    ++released;
}

S32 SDR_CloseIQ(struct USB2_EPResource *,struct USB2_EPResource *,U8,U32,S32);
S32 SDR_RestartIQ(struct USB2_EPResource *,struct USB2_EPResource *,U32);
'''

CASES = r'''
static S32 sink(PTR context,const U8 *buffer,U32 bytes)
{
    int stop=*(int *)context;
    for(U32 i=0;i<bytes;i++) assert(buffer[i]==sample_at(delivered+i));
    delivered+=bytes;
    return !stop;
}
static void run(U32 bytes,int mode)
{
    goal=bytes;queued=completed=delivered=0;
    wire_goal=(goal+bulkres.EndPointMax-1)/bulkres.EndPointMax*bulkres.EndPointMax;
    submits=waiting=signaled=aborted=reaped=released=destalled=opened=fifo=0;
    starts=restart_clears=0;
    fail_fifo=mode==1;
    interrupt=(mode==2||mode==6||mode==7)?3:0;
    detach=mode==3?3:0;
    stall=mode==4?3:(mode>=9&&mode<=11)?1:0;
    repeat_stall=mode==10;
    fail_clear=mode==11;
    short_read=mode==5?3:0;
    exit_stall=mode==6;
    final_actual=mode==12?goal%65536:mode==13?goal%65536-2:0;
    repeated_payload=mode==14;
    int sink_fail=mode==8;
    struct SDRTuning tuning={99500000,2048000,6000000,-1,0,0x34};
    struct SDRIQStatus status;
    int result=SDR_StreamIQStatus(&receiver_reg,0x81,&tuning,goal,sink,&sink_fail,&status);
    assert(status.RepeatedBytes==(repeated_payload?3760:0));
    assert(opened==1&&released==1&&reaped==submits);
    assert(destalled==(mode==4||mode==6||mode==9||mode==11?1:mode==10?2:0));
    assert(starts==((mode>=9&&mode<=11)?2:1));
    assert(restart_clears==((mode>=9&&mode<=11)?1:0));
    if (mode==1) {
        assert(result==RETURN_FAIL&&!submits&&!aborted);
    } else if (mode==7) {
        assert(result==RETURN_OK&&aborted>0&&delivered>0);
    } else if (mode==9) {
        assert(result==RETURN_OK&&completed==goal&&delivered==goal&&aborted==1);
    } else if (mode==12) {
        assert(result==RETURN_OK&&completed==goal&&delivered==goal&&queued==wire_goal);
    } else if (mode==13) {
        assert(result==RETURN_FAIL&&completed==goal-2&&delivered==goal-goal%65536&&queued==wire_goal);
    } else if (mode==14) {
        assert(result==RETURN_WARN&&completed==wire_goal&&delivered==goal&&aborted==0);
    } else if (mode) {
        assert(result==RETURN_FAIL&&aborted>0&&completed<goal);
    } else {
        assert(result==RETURN_OK&&completed==wire_goal&&delivered==goal&&queued==wire_goal&&aborted==0);
    }
}
int main(void)
{
    run(4096000,0);
    run(20480000,0);
    run(2048008,0);
    run(2,0);
    for(int mode=1;mode<=6;mode++) run(4096000,mode);
    run(0,7);
    run(4096000,8);
    run(4096000,9);
    run(4096000,10);
    run(4096000,11);
    run(2048008,12);
    run(2048008,13);
    run(2048008,14);
    puts("SDR stream tests passed for packet-aligned capture, repeated payload, startup stall retry and cleanup");
}
'''


def main():
    driver = Path(__file__).resolve().parents[1]
    sources = []
    for name in ("DrainIQ.c", "RestartIQ.c", "CloseIQ.c", "RepeatIQ.c", "StreamIQ.c"):
        lines = (driver / "src" / name).read_text().splitlines()
        sources.append("\n".join(line for line in lines if not line.startswith("#include ")))

    with tempfile.TemporaryDirectory(prefix="usb2-sdr-stream-") as directory:
        source = Path(directory) / "test.c"
        binary = Path(directory) / "test"
        source.write_text("\n".join([STUBS, *sources, CASES]))
        subprocess.run(
            [os.environ.get("CC", "cc"), "-std=c99", "-O2", "-Wall", "-Wextra",
             "-Werror", str(source), "-o", str(binary)],
            check=True,
        )
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
