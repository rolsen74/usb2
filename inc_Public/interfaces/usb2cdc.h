
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INTERFACES_USB2CDC_H
#define INTERFACES_USB2CDC_H

#include <exec/interfaces.h>
#include <devices/usb2.h>

#define USB2_CDC_DRIVER "cls_CDCControl.Driver"
#define USB2_CDC_INTERFACE "main"
#define USB2_CDC_INTERFACE_VERSION 1
#define USB2_CDC_WRAPPER_HEADER_SIZE 4U
#define USB2_CDC_MEMBER_COUNT 256U
#define USB2_CDC_MAX_TRANSFER 65535U
#define USB2_CDC_MAX_CAPI_TRANSFER ( 2U * USB2_CDC_MAX_TRANSFER )
#define USB2_CDC_MAX_MDLM_NOTICE ( 8U + USB2_CDC_MAX_TRANSFER )
#define USB2_CDC_MAX_ISO_PACKETS 254U
#define USB2_CDC_ISO_INFO_SIZE 4U
#define USB2_CDC_MAX_ISO_DUPLEX ( 16U * 1024U * 1024U )

enum USB2_CDCOperation
{
	USB2_CDC_READ,
	USB2_CDC_WRITE,
	USB2_CDC_DESCRIPTORS,
	USB2_CDC_NOTIFY,
	USB2_CDC_RECEIVE,
	USB2_CDC_SEND,
	USB2_CDC_IDLE,
	USB2_CDC_ACTIVATE,
	USB2_CDC_NOTIFY_ENDPOINT, // Direct Line, Telephone, ISDN and ATM. Value is the IN endpoint address.
	// ISDN and ATM. Value is the number of service intervals. Data contains
	// Value little-endian U16 lengths, then Value fixed-stride packet slots.
	// Length is Value * (2 + stride). Send accepts lengths from zero
	// through the endpoint's payload capacity and leaves Data unchanged.
	// Receive uses zero for empty slots and USB2_ISO_PACKET_ERROR for failed
	// intervals. Padding is zero. Actual is the record size on success and
	// zero on batch failure. Earlier OUT intervals can still have been sent.
	USB2_CDC_ISO_RECEIVE,
	USB2_CDC_ISO_SEND,
	// Request is EPADR_Dir_In or EPADR_Dir_Out. Reply is little-endian
	// U16 slot stride and U16 payload capacity. Does not select the alternate.
	USB2_CDC_ISO_INFO,
	// ISDN and ATM. Request is the number of batches and Value the intervals
	// per batch. The alternate must have ISO IN and OUT with equal periods.
	// Data holds all the OUT records, then space for all the IN records.
	// Each uses the single-direction layout above and its own endpoint stride.
	// Actual is the full combined size on success and zero on failure.
	// On failure, IN records may be partly updated and OUT may already have sent.
	USB2_CDC_ISO_DUPLEX,
	// ISDN and ATM. Request is a USB2_CDCISOStreamMode. Value is the
	// number of service intervals per batch. Two-way streams require
	// matching service intervals. SPLIT is ISDN only and requires a shared
	// USB terminal. DataInterface and Alternate select IN. Reserved holds
	// OUT interface in its low byte and OUT alternate in its high byte.
	// Reserved is zero otherwise. Data points to a USB2_CDCISOStream and
	// Length is its size. Actual counts completed batches
	// (accepted by Consume where present), saturating at U32_MAX.
	USB2_CDC_ISO_STREAM,
	// ISDN, CAPI, ATM, MDLM and OBEX. Returns one byte per interface
	// number. A value of one identifies a member with a usable alternate.
	USB2_CDC_DATA_MEMBERS,
	// ISDN bulk. Data is the wire header (little-endian total size,
	// destination, source) followed by the payload. On short receive
	// Actual contains the required capacity and the record stays pending.
	USB2_CDC_WRAPPER_RECEIVE,
	USB2_CDC_WRAPPER_SEND
};

enum USB2_CDCResult
{
	USB2_CDC_OK,
	USB2_CDC_NO_FUNCTION,
	USB2_CDC_BAD_ARGUMENT,
	USB2_CDC_NO_MEMORY,
	USB2_CDC_IO_ERROR,
	USB2_CDC_UNSUPPORTED,
	USB2_CDC_SHORT_BUFFER,
	USB2_CDC_CANCELLED,
	USB2_CDC_BUSY,
	USB2_CDC_STREAM_GAP
};

enum USB2_CDCISOStreamMode
{
	USB2_CDC_STREAM_DUPLEX,
	USB2_CDC_STREAM_IN,
	USB2_CDC_STREAM_OUT,
	USB2_CDC_STREAM_SPLIT,
	// ATM single-packet ISO IN. Consume receives complete ATM cells
	// or segments using the format already selected on the interface.
	USB2_CDC_STREAM_ATM_FRAMED_IN
};

enum USB2_CDCStreamOutput
{
	USB2_CDC_STREAM_BATCH,
	USB2_CDC_STREAM_END,
	USB2_CDC_STREAM_ERROR
};

struct USB2_CDCISOStream
{
	PTR UserData;
	// Callbacks run in the calling task. Raw streams use ISO_SEND and
	// ISO_RECEIVE records. ATM framed IN may call Consume zero or more
	// times per batch, once per complete ATM cell or segment.
	// The record pointer is valid during the callback.
	// Produce returns a USB2_CDCStreamOutput. Consume returns TRUE on success.
	// IN calls Produce with NULL and size zero to request another batch.
	// OUT does not call Consume. It may be NULL in that mode.
	// Ctrl-C is processed between callbacks. Detach can stop USB requests
	// while a callback runs. Control waits for the callback to return.
	S32 (*Produce)( PTR user, U8 *record, U32 size );
	S32 (*Consume)( PTR user, const U8 *record, U32 size );
};

struct USB2_CDCInfo
{
	// FunctionID and InterfaceNumber identify an interface while the function is attached.
	USB2_ID FunctionID;
	U16 VendorID;
	U16 ProductID;
	U8 InterfaceNumber;
	U8 SubClass;
	U8 Protocol;
	U8 Reserved;
};

struct USB2_CDCCommand
{
	U8 Operation;
	U8 Request;
	U16 Value;
	U8 DataInterface;
	U8 Alternate;
	U16 Reserved;
};

struct USB2DriverIFace;
struct USB2_DriverMessage;

struct USB2CDCIFace
{
	struct InterfaceData Data;
	U32 APICALL (*Obtain)( struct USB2CDCIFace *Self );
	U32 APICALL (*Release)( struct USB2CDCIFace *Self );
	void APICALL (*Expunge)( struct USB2CDCIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2CDCIFace *Self );

	U32 APICALL (*Entry)( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
	// Returns the total bound interface count, even when capacity limits the copy.
	U32 APICALL (*GetInterfaces)( struct USB2CDCIFace *Self, struct USB2_CDCInfo *entries, U32 capacity );
	S32 APICALL (*Control)( struct USB2CDCIFace *Self, const struct USB2_CDCInfo *target,
		const struct USB2_CDCCommand *command, U8 *data, U32 length, U32 *actual );
};

#endif
