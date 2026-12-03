
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_AV_H
#define USB2_AV_H

#include <proto/exec.h>
#include <devices/timer.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2av.h>

#define AV_HEADER_SIZE 16U
#define AV_ALIGNMENT 32U
#define AV_BUFFER_SIZE 8192U
#define AV_TIMEOUT 2000000U
#define AV_VENDOR_BIT 0x01000000U
#define AV_Cancelled(request) ( __atomic_load_n( &(request)->Cancelled, __ATOMIC_ACQUIRE ) || \
	( (request)->Parent && __atomic_load_n( &(request)->Parent->Cancelled, __ATOMIC_ACQUIRE ) ) )

struct AVDriver
{
	struct Library Library;
	struct SignalSemaphore Lock;
	struct List Functions;
};

enum AVFrameKind
{
	AV_FRAME_NULL,
	AV_FRAME_NOTIFY,
	AV_FRAME_RESPONSE
};

enum AVOperation
{
	AV_CONTROL,
	AV_CAPTURE,
	AV_GET_EVENT,
	AV_STREAM_INFO,
	AV_PLAYBACK
};

struct AVFunction
{
	struct Node Node;
	struct USB2_AVInfo Info;
	struct USB2IFace *USB;
	struct USB2_Interface *Interface;
	struct USB2_Register *Registration;
	struct MsgPort *Commands;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	struct MsgPort *ClockPort;
	struct TimeRequest *Clock;
	struct List Events;
	struct AVRequest *Exchange;
	U8 Header[AV_HEADER_SIZE];
	U8 *Incoming;
	U32 HeaderUsed;
	U32 BodyUsed;
	U32 BodySize;
	U32 BodyPadded;
	enum AVFrameKind FrameKind;
	S32 ReceiveError;
	U8 EventSmall[8];
	U32 EventBytes;
	U32 EventCount;
	U32 EventsDropped;
	U32 Speed;
	U32 Ticks;
	S32 ReadIdle;
	S32 Writing;
	U32 AVDDGeneration;
	U32 SelectorGeneration;
	U16 StreamEntity;
	U8 FirstInterface;
	U8 InterfaceCount;
	S32 LegacyProfile;
	S32 ReadPending;
	S32 IdlePending;
	S32 NullPending;
	S32 DrainPending;
	S32 ClockPending;
	S32 RecoveryFailed;
	S32 Streaming;
	S32 StreamIO;
	S32 ControlFault;
	S32 Active;
	S32 Stopped;
	S32 Detached;
};

struct AVRequest
{
	struct Message Message;
	struct USB2_AVCommand Command;
	struct USB2_AVEvent *Event;
	struct USB2_AVStreamInfo *Stream;
	const struct AVRequest *Parent;
	enum AVOperation Operation;
	const U8 *Input;
	U8 *Output;
	U32 Size;
	U32 Capacity;
	U32 Actual;
	U32 StreamInterface;
	U32 Alternate;
	U32 Packets;
	U32 Direction;
	U32 MinimumBytes;
	U32 Mode;
	U16 Entity;
	volatile U32 Cancelled;
	S32 Complete;
	S32 Result;
};

U32 AV_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
U32 AV_GetFunctions( struct USB2AVIFace *Self, struct USB2_AVInfo *entries, U32 capacity );
S32 AV_Control( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	const struct USB2_AVCommand *command, const U8 *input, U32 size, U8 *output, U32 capacity, U32 *actual );
S32 AV_Capture( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U32 alternate, U32 packets, U8 *output, U32 capacity, U32 *actual );
S32 AV_Submit( struct USB2AVIFace *Self, const struct USB2_AVInfo *target, struct AVRequest *request );
S32 AV_Open( struct AVFunction *av );
S32 AV_Close( struct AVFunction *av );
U8 *AV_GetConfig( struct AVFunction *av, U32 *size );
S32 AV_Identify( struct AVFunction *av );
S32 AV_GetEvent( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	struct USB2_AVEvent *event, U8 *output, U32 capacity, U32 *actual );
S32 AV_StreamInfo( struct USB2AVIFace *Self, const struct USB2_AVInfo *target, U32 interface,
	U32 alternate, U32 direction, struct USB2_AVStreamInfo *info );
S32 AV_CaptureMode( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U16 entity, U32 mode, U32 minimum, U32 packets, U8 *output, U32 capacity, U32 *actual );
S32 AV_Playback( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U32 alternate, U32 packets, const U8 *input, U32 size, U32 *actual );
S32 AV_DescribeStream( struct AVFunction *av, struct AVRequest *request );
S32 AV_DequeueEvent( struct AVFunction *av, struct AVRequest *request );
void AV_QueueEvent( struct AVFunction *av, const U8 *header, const U8 *data, U32 size );
void AV_ClearEvents( struct AVFunction *av );
S32 AV_StartClock( struct AVFunction *av );
void AV_StopClock( struct AVFunction *av );
S32 AV_ServiceControl( struct AVFunction *av );
U32 AV_ServiceMask( struct AVFunction *av );
void AV_ProcessRequests( struct AVFunction *av );
void AV_ResetReceive( struct AVFunction *av );
U32 AV_Get32( const U8 *data );
S32 AV_CheckStop( struct AVFunction *av );
S32 AV_Exchange( struct AVFunction *av, struct AVRequest *request );
S32 AV_ReadStream( struct AVFunction *av, struct AVRequest *request );

#endif
