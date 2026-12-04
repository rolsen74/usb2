
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef UWB_H
#define UWB_H

#include <proto/exec.h>
#include <devices/timer.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2uwb.h>

#define UWB_EXEC_RC_CMD 40
#define UWB_DEV_ADDR 17
#define UWB_GET_IE 18
#define UWB_EVENT_BUFFER_SIZE USB2_UWB_MAX_MESSAGE
#define UWB_EVENT_COUNT 8
#define UWB_RETRY_US 100000U
#define UWB_TRANSFER_TIMEOUT 1000000U

struct UWBDriver
{
	struct Library Library;
	struct SignalSemaphore Lock;
	struct List Controllers;
};

struct UWBRequest
{
	struct Message Message;
	const U8 *Input;
	U8 *Output;
	U32 Length;
	U32 Capacity;
	U32 Actual;
	U32 Timeout;
	U32 Result;
};

struct UWBEvent
{
	U32 Length;
	U8 Data[UWB_EVENT_BUFFER_SIZE];
};

struct UWBController
{
	struct Node Node;
	struct USB2_UWBInfo Info;
	struct UWBDriver *Base;
	struct USB2IFace *USB;
	struct MsgPort *Commands;
	struct MsgPort *ClockPort;
	struct TimeRequest *ClockRequest;
	struct UWBEvent History[UWB_EVENT_COUNT];
	U8 CommandData[UWB_EVENT_BUFFER_SIZE];
	U32 EventHead;
	U32 EventCount;
	U32 EventErrors;
	U8 Context;
	U8 RetiredContext[256];
	U8 EventRetry;
	U8 EventStall;
	U8 EventPending;
	U8 EventLoss;
	struct USB2_Register *Registration;
	struct USB2_EPResource *Events;
	S32 Stopped;
};

U32 UWB_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
U32 UWB_GetControllers( struct USB2UWBIFace *Self, struct USB2_UWBInfo *entries, U32 capacity );
S32 UWB_Check_Stop( struct UWBController *controller, U32 signals );
void UWB_Read_Info( struct UWBController *controller );
void UWB_Exchange( struct UWBController *controller, struct UWBRequest *command );
void UWB_PollEvents( struct UWBController *controller, const U8 *match, struct UWBRequest *command );
void UWB_RecoverEvents( struct UWBController *controller );
void UWB_StartEvents( struct UWBController *controller );
void UWB_StopEvents( struct UWBController *controller );
U32 UWB_Command( struct USB2UWBControlIFace *Self, USB2_ID function, U8 interface,
	const U8 *command, U32 length, U8 *reply, U32 capacity, U32 *actual, U32 timeoutMs );
U32 UWB_ReadEvent( struct USB2UWBControlIFace *Self, USB2_ID function, U8 interface,
	U8 *event, U32 capacity, U32 *actual );

#endif
