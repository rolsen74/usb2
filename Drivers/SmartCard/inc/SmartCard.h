
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef DRIVERS_SMARTCARD_H
#define DRIVERS_SMARTCARD_H

#include <proto/exec.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2smartcard.h>
#include <devices/usb2.h>
#include <interfaces/timer.h>
#include <devices/timer.h>

// --

#define CCID_HEADER 10U
#define CCID_MAX_MESSAGE ( USB2SMARTCARD_EXTENDED_COMMAND_MAX + CCID_HEADER )

#define CCID_IO_US 2000000U
#define CCID_COMMAND_US 300000000U
#define CCID_UNKNOWN_WAIT_US CCID_COMMAND_US
#define CCID_RECOVERY_US 5000000U
#define CCID_EVENT_HISTORY 16U
#define CCID_OP_PARAMETERS USB2SCC_GetParameters
#define CCID_OP_OPEN_SESSION ( CCID_OP_PARAMETERS + 1U )
#define CCID_OP_CLOSE_SESSION ( CCID_OP_OPEN_SESSION + 1U )

enum SmartCardReceiveMode
{
	CCID_RECEIVE_NORMAL,
	CCID_RECEIVE_RECOVERY,
	CCID_RECEIVE_ABORT,
	CCID_RECEIVE_EXTENDED,
	CCID_RECEIVE_SECURE
};

struct SmartCardReader
{
	struct USB2SmartCardInfo Info;
	struct USB2SmartCardCapabilities Capabilities;
	struct USB2SmartCardDescriptorInfo Descriptor;
	struct USB2_Register *Registration;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	struct USB2_EPResource *Events;
	struct SmartCardDriver *Base;
	struct USB2IFace *USB;
	struct TimeRequest *ClockRequest;
	struct TimerIFace *Clock;
	struct MsgPort *Commands;
	struct Task *Owner;
	struct SmartCardCommand *Active;
	U8 *Buffer;
	U32 Instance;
	U32 ReceiveSize;
	U32 Protocols;
	U32 FirstWaitUS;
	U32 SlotSession[256];
	U8 Activated[256];
	U32 NextSession;
	U32 WaitUS[256];
	U32 ActiveClock[256];
	U8 TimingParameters[256][7];
	U8 TimingType[256];
	uint64_t EventNext;
	struct USB2SmartCardEventRecord EventHistory[CCID_EVENT_HISTORY];
	U32 EventCount;
	LONG EventResult;
	U8 EventActive;
	U8 EventErrors;
	U8 Voltages;
	U8 PINSupport;
	U8 BulkIn;
	U8 BulkOut;
	U8 InterruptIn;
	U8 Interface;
	U8 Sequence;
	U8 ActiveSequence;
	U8 WireSlot;
	BOOL WirePending;
	U8 CommandSent;
	U8 Recovering;
	U8 Stopped;
	U8 Faulted;
};

struct SmartCardDriver
{
	struct Library Library;
	struct SignalSemaphore Lock;
	struct SmartCardReader *Readers[USB2SMARTCARD_UNITS];
	U32 NextInstance;
};

struct SmartCardCommand
{
	struct Message Message;
	struct USB2SmartCardReply Reply;
	U8 Input[USB2SMARTCARD_APDU_MAX];
	U8 Output[USB2SMARTCARD_RAW_MAX];
	ULONG InputSize;
	ULONG OutputLimit;
	ULONG Slot;
	ULONG Session;
	U32 StartUS;
	U32 BudgetUS;
	volatile U8 Cancelled;
	U8 Voltage;
	U8 Protocol;
	U8 BWI;
	U8 T1;
	U8 Control[3];
	ULONG ValueCount;
	enum USB2SmartCardValueList ValueList;
	U32 Operation;
	LONG Result;
};

U32 SmartCard_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
S32 SmartCard_Parse( struct USB2_DriverMessage *msg, struct SmartCardReader *reader );
LONG SmartCard_OpenSession( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance, ULONG slot, ULONG *session );
LONG SmartCard_CloseSession( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance, ULONG slot, ULONG session );
LONG SmartCard_CommandSession( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance, ULONG slot,
	ULONG session, enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply, ULONG timeoutMs );
LONG SmartCard_GetDescriptorInfo( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
	struct USB2SmartCardDescriptorInfo *descriptor );
LONG SmartCard_GetInfo( struct USB2SmartCardIFace *Self, ULONG unit, struct USB2SmartCardInfo *info );
LONG SmartCard_Command( struct USB2SmartCardIFace *Self, ULONG unit, ULONG slot,
	enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply );
LONG SmartCard_GetInstance( struct USB2SmartCardIFace *Self, ULONG unit,
	struct USB2SmartCardInfo *info, ULONG *instance );
LONG SmartCard_CommandInstance( struct USB2SmartCardIFace *Self, ULONG unit, ULONG instance, ULONG slot,
	enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply );
LONG SmartCard_GetParameters( struct USB2SmartCardParametersIFace *Self, ULONG unit, ULONG instance,
	ULONG slot, struct USB2SmartCardParameters *parameters, struct USB2SmartCardReply *reply );
void SmartCard_Notice( struct SmartCardReader *reader, U32 signals );
void SmartCard_OpenEvents( struct SmartCardReader *reader );
void SmartCard_PollEvents( struct SmartCardReader *reader );
void SmartCard_CloseEvents( struct SmartCardReader *reader );
LONG SmartCard_ReadEventRecord( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
	uint64_t *cursor, struct USB2SmartCardEventRecord *event );
LONG SmartCard_GetCursor( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance, uint64_t *cursor );
LONG SmartCard_ReadEvent( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance,
	uint64_t *cursor, struct USB2SmartCardEvent *event );
LONG SmartCard_GetCapabilities( struct USB2SmartCardCapabilitiesIFace *Self, ULONG unit, ULONG instance,
	struct USB2SmartCardCapabilities *capabilities );
LONG SmartCard_GetValues( struct USB2SmartCardCapabilitiesIFace *Self, ULONG unit, ULONG instance,
	enum USB2SmartCardValueList list, ULONG *values, ULONG capacity, ULONG *count );
LONG SmartCard_QueryValues( struct SmartCardReader *reader, struct SmartCardCommand *command );
void SmartCard_ClearTiming( struct SmartCardReader *reader, U8 slot );
U32 SmartCard_WaitTime( struct SmartCardReader *reader, U8 slot, U8 protocol, const U8 *parameters );
U32 SmartCard_Now( struct SmartCardReader *reader );
BOOL SmartCard_SessionLost( struct SmartCardReader *reader );
S32 SmartCard_Transfer( struct SmartCardReader *reader, struct USB2_EPResource *endpoint,
	U16 operation, U8 *buffer, U32 length, U32 start, U32 budget, U32 timeout, U32 *actual );
LONG SmartCard_Receive( struct SmartCardReader *reader, U8 slot, U8 sequence, U8 expected,
	U32 capacity, U32 start, U32 budget, enum SmartCardReceiveMode mode, U32 *length, S32 *usbError );
BOOL SmartCard_Recover( struct SmartCardReader *reader, struct USB2_EPResource *endpoint,
	S32 usbError, U8 slot, U8 sequence, U8 expected, U32 capacity, BOOL abortable );
LONG SmartCard_Exchange( struct SmartCardReader *reader, struct SmartCardCommand *command );
LONG SmartCard_ExtendedExchange( struct SmartCardReader *reader, struct SmartCardCommand *command );

// --

static inline U32
CCID_Read32( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) |
		( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

static inline void
CCID_Write32( U8 *data, U32 value )
{
	data[0] = value;
	data[1] = value >> 8;
	data[2] = value >> 16;
	data[3] = value >> 24;
}

#endif
