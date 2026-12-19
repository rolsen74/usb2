
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INTERFACES_USB2AV_H
#define INTERFACES_USB2AV_H

#include <exec/interfaces.h>
#include <devices/usb2.h>

#define USB2_AV_DRIVER "cls_AVControl.Driver"
#define USB2_AV_INTERFACE "main"

#define USB2_AV_CONTROL_SUBCLASS 0x01
#define USB2_AV_VIDEO_SUBCLASS 0x02
#define USB2_AV_AUDIO_SUBCLASS 0x03
#define USB2_AV_PROTOCOL_1_0 0x10
#define USB2_AV_MAX_PAYLOAD 0x00ffffffU
#define USB2_AV_MAX_CAPTURE_PACKETS 4096U
#define USB2_AV_INTERFACE_VERSION 1U

#define USB2_AV_SETR 1
#define USB2_AV_SET 2
#define USB2_AV_GET 3
#define USB2_AV_CURRENT 1
#define USB2_AV_NEXT 2

enum USB2_AVResult
{
	USB2_AV_OK,
	USB2_AV_NO_FUNCTION,
	USB2_AV_BAD_ARGUMENT,
	USB2_AV_NO_MEMORY,
	USB2_AV_IO_ERROR,
	USB2_AV_BAD_RESPONSE,
	USB2_AV_REJECTED,
	USB2_AV_SHORT_BUFFER,
	USB2_AV_NO_EVENT,
	USB2_AV_BUSY,
	USB2_AV_CANCELLED,
	USB2_AV_DISCONTINUITY,
	USB2_AV_RECOVERY_FAILED,
	USB2_AV_CONFIG_CHANGED
};

struct USB2_AVInfo
{
	USB2_ID FunctionID;
	U16 VendorID;
	U16 ProductID;
	U8 InterfaceNumber;
	U8 Reserved[3];
};

struct USB2_AVCommand
{
	U16 Entity;
	U16 Selector;
	U16 InputPin;
	U16 InputChannel;
	U16 OutputChannel;
	U8 Type;
	U8 Property;
};

struct USB2_AVEvent
{
	struct USB2_AVCommand Address;
	U32 Dropped;
	U8 Vendor;
	U8 Reserved[3];
};

struct USB2_AVStreamInfo
{
	U32 BytesPerInterval;
	U32 SlotStride;
	U8 Interface;
	U8 Alternate;
	U8 Endpoint;
	U8 Interval;
	U8 Subclass;
	U8 Attributes;
	U16 Entity;
};

struct USB2DriverIFace;
struct USB2_DriverMessage;

struct USB2AVIFace
{
	struct InterfaceData Data;
	U32 APICALL (*Obtain)( struct USB2AVIFace *Self );
	U32 APICALL (*Release)( struct USB2AVIFace *Self );
	void APICALL (*Expunge)( struct USB2AVIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2AVIFace *Self );

	U32 APICALL (*Entry)( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
	U32 APICALL (*GetFunctions)( struct USB2AVIFace *Self, struct USB2_AVInfo *entries, U32 capacity );
	S32 APICALL (*Control)( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
		const struct USB2_AVCommand *command, const U8 *input, U32 size, U8 *output, U32 capacity, U32 *actual );
	// Each result is a little-endian U16 packet length followed by its payload.
	// USB2_ISO_PACKET_ERROR marks a failed interval without any payload.
	S32 APICALL (*Capture)( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
		U32 interface, U32 alternate, U32 packets, U8 *output, U32 capacity, U32 *actual );
	// A short buffer leaves the next event queued.
	S32 APICALL (*GetEvent)( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
		struct USB2_AVEvent *event, U8 *output, U32 capacity, U32 *actual );
	S32 APICALL (*StreamInfo)( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
		U32 interface, U32 alternate, U32 direction, struct USB2_AVStreamInfo *info );
	// Playback accepts the same length-prefix format as Capture.
	S32 APICALL (*Playback)( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
		U32 interface, U32 alternate, U32 packets, const U8 *input, U32 size, U32 *actual );
	// Configure the advertised AVData entity while disabled and select the smallest adequate IN alternate.
	S32 APICALL (*CaptureMode)( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
		U32 interface, U16 entity, U32 mode, U32 minimum, U32 packets, U8 *output, U32 capacity, U32 *actual );
};

#endif
