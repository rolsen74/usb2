
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INTERFACES_USB2UWB_H
#define INTERFACES_USB2UWB_H

#include <exec/interfaces.h>
#include <devices/usb2.h>

#define USB2_UWB_DRIVER "cls_UWB.Driver"
#define USB2_UWB_INTERFACE "uwb"
#define USB2_UWB_CONTROL_INTERFACE "uwb-control"
#define USB2_UWB_CONTROL_VERSION 1
#define USB2_UWB_MAX_MESSAGE 4096U
#define USB2_UWB_MAX_TIMEOUT_MS 10000U
#define USB2_UWB_CLASS_SUBCLASS 0x01
#define USB2_UWB_CLASS_PROTOCOL 0x02

#define USB2_UWB_HAS_ADDRESS ( 1U << 0 )
#define USB2_UWB_HAS_IES ( 1U << 1 )

struct USB2_UWBInfo
{
	USB2_ID FunctionID;
	U16 VendorID;
	U16 ProductID;
	U16 InformationBytes;
	U8 InterfaceNumber;
	U8 Flags;
	U8 Address[6];
	U8 Reserved[2];
};

struct USB2UWBIFace
{
	struct InterfaceData Data;
	U32 APICALL (*Obtain)( struct USB2UWBIFace *Self );
	U32 APICALL (*Release)( struct USB2UWBIFace *Self );
	void APICALL (*Expunge)( struct USB2UWBIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2UWBIFace *Self );
	// Returns the number of attached controllers. Copies at most capacity entries.
	U32 APICALL (*GetControllers)( struct USB2UWBIFace *Self, struct USB2_UWBInfo *entries, U32 capacity );
};

enum USB2_UWBResult
{
	USB2_UWB_OK,
	USB2_UWB_BAD_ARGUMENT,
	USB2_UWB_NO_MEMORY,
	USB2_UWB_DETACHED,
	USB2_UWB_TIMEOUT,
	USB2_UWB_IO_ERROR,
	USB2_UWB_SHORT_BUFFER,
	USB2_UWB_NO_EVENT,
	USB2_UWB_EVENT_LOSS,
	USB2_UWB_CONTEXT_EXHAUSTED
};

struct USB2UWBControlIFace
{
	struct InterfaceData Data;
	U32 APICALL (*Obtain)( struct USB2UWBControlIFace *Self );
	U32 APICALL (*Release)( struct USB2UWBControlIFace *Self );
	void APICALL (*Expunge)( struct USB2UWBControlIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2UWBControlIFace *Self );
	// The driver assigns context and starts the timeout at dispatch. Zero means 2000 ms.
	// Context 0xff sends a notification response and returns zero reply bytes.
	// SHORT_BUFFER reports the reply length after execution. Supply MAX_MESSAGE for any reply.
	// The returned record contains the controller's wire result, including unknown-command replies.
	// CONTEXT_EXHAUSTED means every context has an uncertain reply outstanding.
	U32 APICALL (*Command)( struct USB2UWBControlIFace *Self, USB2_ID function, U8 interface,
		const U8 *command, U32 length, U8 *reply, U32 capacity, U32 *actual, U32 timeoutMs );
	// One consuming queue per interface. SHORT_BUFFER leaves its head queued.
	// EVENT_LOSS is one-shot. Overflow drops the oldest indication.
	U32 APICALL (*ReadEvent)( struct USB2UWBControlIFace *Self, USB2_ID function, U8 interface,
		U8 *event, U32 capacity, U32 *actual );
};

#endif
