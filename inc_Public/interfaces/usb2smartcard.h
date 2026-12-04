
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef INTERFACES_USB2SMARTCARD_H
#define INTERFACES_USB2SMARTCARD_H

#include <exec/interfaces.h>
#include <stdint.h>

// --

#define USB2SMARTCARD_DRIVER "cls_SmartCard.Driver"
#define USB2SMARTCARD_INTERFACE "ccid"
#define USB2SMARTCARD_VERSION 1
#define USB2SMARTCARD_INSTANCE_INTERFACE "ccid-instance"
#define USB2SMARTCARD_INSTANCE_VERSION 2
#define USB2SMARTCARD_EVENTS_INTERFACE "ccid-events"
#define USB2SMARTCARD_EVENTS_VERSION 1
#define USB2SMARTCARD_CAPABILITIES_INTERFACE "ccid-capabilities"
#define USB2SMARTCARD_CAPABILITIES_VERSION 1
#define USB2SMARTCARD_VALUES_MAX 255
#define USB2SMARTCARD_EVENT_BYTES 64
#define USB2SMARTCARD_UNITS 32
#define USB2SMARTCARD_APDU_MAX 261
#define USB2SMARTCARD_APDU_RESPONSE_MAX 258
#define USB2SMARTCARD_EXTENDED_COMMAND_MAX 65544U
#define USB2SMARTCARD_EXTENDED_RESPONSE_MAX 65538U
#define USB2SMARTCARD_EXTENDED_REVISION 6
#define USB2SMARTCARD_CONTROL_REVISION 7
#define USB2SMARTCARD_READER_REVISION 8
#define USB2SMARTCARD_READER_INTERFACE "ccid-reader"
#define USB2SMARTCARD_READER_VERSION 1
#define USB2SMARTCARD_RAW_MAX 261
#define USB2SMARTCARD_ATR_MAX 33
#define USB2SMARTCARD_SHORT_APDU 0x00020000UL
#define USB2SMARTCARD_EXTENDED_APDU 0x00040000UL

// Optional one-byte PowerOn input for CommandInstance, driver revision 7.
enum USB2SmartCardVoltage
{
	USB2SC_VoltageAutomatic,
	USB2SC_Voltage5V,
	USB2SC_Voltage3V,
	USB2SC_Voltage1V8
};

enum USB2SmartCardOperation
{
	USB2SCC_Status,
	USB2SCC_PowerOn,
	USB2SCC_PowerOff,
	USB2SCC_Exchange,
	USB2SCC_ExchangeExtended,
	// CommandInstance, driver revision 7. Raw exchange returns uninterpreted bytes.
	// Character exchange uses outputSize as wLevelParameter.
	USB2SCC_ExchangeTPDU,
	USB2SCC_ExchangeCharacter,
	// Set takes USB2SmartCardParameters. Both return USB2SmartCardParameters.
	USB2SCC_SetParameters,
	USB2SCC_ResetParameters,
	// APDU-level PIN pad. Input is CCID 6.1.11 abPINOperationDataStructure
	// with a short VERIFY or CHANGE REFERENCE DATA APDU template.
	USB2SCC_Secure,
	// Revision 8 CommandInstance controls.
	USB2SCC_SetRateClock,       // USB2SmartCardRateClock input and applied output.
	USB2SCC_Escape,             // Opaque vendor input and output, up to RAW_MAX bytes.
	USB2SCC_Clock,              // One byte, 0 to restart or 1 to stop. Returns clock status.
	USB2SCC_T0Classes,          // Three bytes: change bitmap, GET RESPONSE CLA, ENVELOPE CLA.
	USB2SCC_Mechanical,         // One byte, 4 to lock or 5 to unlock.
	USB2SCC_ClockStatus,        // Returns the slot clock status as one byte.
	USB2SCC_ExchangeT1TPDU,     // First input byte is bBWI, followed by wire bytes.
	USB2SCC_ExchangeT1Character, // First input byte is bBWI, followed by wire bytes.
	USB2SCC_GetParameters      // Returns USB2SmartCardParameters.
};

enum USB2SmartCardResult
{
	USB2SC_Okay,
	USB2SC_NoReader,
	USB2SC_BadArgument,
	USB2SC_NoMemory,
	USB2SC_USBError,
	USB2SC_ProtocolError,
	USB2SC_ReaderError,
	USB2SC_BufferTooSmall,
	USB2SC_Unsupported,
	USB2SC_NoEvent,
	USB2SC_EventOverflow,
	USB2SC_Busy,
	USB2SC_StaleSession,
	USB2SC_Cancelled
};

enum USB2SmartCardState
{
	USB2SC_Active,
	USB2SC_Inactive,
	USB2SC_NoCard,
	USB2SC_Unknown
};

struct USB2SmartCardRateClock
{
	ULONG ClockKHz;
	ULONG RateBps;
};

struct USB2SmartCardDescriptorInfo
{
	ULONG Protocols;
	ULONG MaxIFSD;
	ULONG Mechanical;
	UWORD Revision;
	UWORD LCDLayout;
	UBYTE VoltageSupport;
	UBYTE PINSupport;
	UBYTE BusySlots;
	UBYTE GetResponseCLA;
	UBYTE EnvelopeCLA;
};


struct USB2SmartCardInfo
{
	ULONG MaxMessage;
	ULONG Features;
	UWORD Vendor;
	UWORD Product;
	UWORD Slots;
};

struct USB2SmartCardReply
{
	ULONG Length;
	UBYTE State;
	UBYTE ReaderError;
};

struct USB2SmartCardEvent
{
	ULONG Slots;
	UBYTE SlotBits[USB2SMARTCARD_EVENT_BYTES]; // Presence, then change bit, for each slot.
};

/*
 * Calls are synchronous. A reader's slots share one USB command queue.
 * PowerOn and Exchange require buffers of ATR_MAX and APDU_RESPONSE_MAX
 * respectively. BufferTooSmall is returned before submitting the command.
 * A USB or protocol error may leave the result of a dispatched APDU unknown.
 * Version 1 unit numbers select the current reader. Version 2 callers can
 * bind an individual command to the instance returned by GetInstance.
 * ExchangeExtended is available through CommandInstance in driver 1.6.
 * It takes an extended-format APDU. Output capacity is Le + 2, or 2
 * without Le. A two-byte Le of zero means 65,536 expected data bytes.
 * A transport or protocol failure can leave the card's outcome unknown.
 */
struct USB2SmartCardIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2SmartCardIFace *Self );
	ULONG APICALL (*Release)( struct USB2SmartCardIFace *Self );
	void APICALL (*Expunge)( struct USB2SmartCardIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2SmartCardIFace *Self );

	LONG APICALL (*GetInfo)( struct USB2SmartCardIFace *Self, ULONG unit, struct USB2SmartCardInfo *info );
	LONG APICALL (*Command)( struct USB2SmartCardIFace *Self, ULONG unit, ULONG slot,
		enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
		APTR output, ULONG outputSize, struct USB2SmartCardReply *reply );

	/* Version 2 */
	LONG APICALL (*GetInstance)( struct USB2SmartCardIFace *Self, ULONG unit,
		struct USB2SmartCardInfo *info, ULONG *instance );
	LONG APICALL (*CommandInstance)( struct USB2SmartCardIFace *Self, ULONG unit, ULONG instance,
		ULONG slot, enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
		APTR output, ULONG outputSize, struct USB2SmartCardReply *reply );
};

enum USB2SmartCardEventType
{
	USB2SC_SlotChanged,
	USB2SC_HardwareError,
	USB2SC_EventGap
};

struct USB2SmartCardEventRecord
{
	struct USB2SmartCardEvent Change;
	UBYTE Type;
	UBYTE Slot;
	UBYTE Sequence;
	UBYTE Error;
	UBYTE SequenceValid;
};


struct USB2SmartCardReaderIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2SmartCardReaderIFace *Self );
	ULONG APICALL (*Release)( struct USB2SmartCardReaderIFace *Self );
	void APICALL (*Expunge)( struct USB2SmartCardReaderIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2SmartCardReaderIFace *Self );
	LONG APICALL (*GetDescriptorInfo)( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
		struct USB2SmartCardDescriptorInfo *descriptor );
	// Use a cursor obtained from ccid-events GetCursor.
	LONG APICALL (*ReadEventRecord)( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
		uint64_t *cursor, struct USB2SmartCardEventRecord *event );
	// Session ownership applies to one reader instance and slot. The
	// worker invalidates it on observed removal, replacement or event loss.
	LONG APICALL (*OpenSession)( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
		ULONG slot, ULONG *session );
	LONG APICALL (*CloseSession)( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
		ULONG slot, ULONG session );
	// timeoutMs is the wire budget after dequeue (0 for default, maximum 300000).
	// Ctrl-C cancels the caller's command. A dispatched APDU may already have executed.
	LONG APICALL (*CommandSession)( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
		ULONG slot, ULONG session, enum USB2SmartCardOperation operation, CONST_APTR input,
		ULONG inputSize, APTR output, ULONG outputSize, struct USB2SmartCardReply *reply, ULONG timeoutMs );
};


struct USB2SmartCardEventIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2SmartCardEventIFace *Self );
	ULONG APICALL (*Release)( struct USB2SmartCardEventIFace *Self );
	void APICALL (*Expunge)( struct USB2SmartCardEventIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2SmartCardEventIFace *Self );

	// GetCursor starts at the next event. Use the ccid-instance reader instance.
	LONG APICALL (*GetCursor)( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance, uint64_t *cursor );
	// Poll without blocking. Overflow advances to the oldest retained record or past a capture gap.
	LONG APICALL (*ReadEvent)( struct USB2SmartCardEventIFace *Self, ULONG unit, ULONG instance,
		uint64_t *cursor, struct USB2SmartCardEvent *event );
};

enum USB2SmartCardValueList
{
	USB2SC_ClockFrequencies = 2,
	USB2SC_DataRates = 3
};

struct USB2SmartCardCapabilities
{
	ULONG DefaultClockKHz;
	ULONG MaximumClockKHz;
	ULONG DefaultRateBps;
	ULONG MaximumRateBps;
	ULONG ClockCount;
	ULONG RateCount;
};

struct USB2SmartCardCapabilitiesIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2SmartCardCapabilitiesIFace *Self );
	ULONG APICALL (*Release)( struct USB2SmartCardCapabilitiesIFace *Self );
	void APICALL (*Expunge)( struct USB2SmartCardCapabilitiesIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2SmartCardCapabilitiesIFace *Self );

	// Obtain the instance with ccid-instance. Counts come from the descriptor.
	LONG APICALL (*GetCapabilities)( struct USB2SmartCardCapabilitiesIFace *Self, ULONG unit,
		ULONG instance, struct USB2SmartCardCapabilities *capabilities );
	// Capacity and count are in ULONGs. Native values are kHz or bps.
	// BufferTooSmall gives the required count. Other failures set count to zero.
	LONG APICALL (*GetValues)( struct USB2SmartCardCapabilitiesIFace *Self, ULONG unit,
		ULONG instance, enum USB2SmartCardValueList list, ULONG *values, ULONG capacity, ULONG *count );
};

#define USB2SMARTCARD_PARAMETERS_INTERFACE "ccid-parameters"
#define USB2SMARTCARD_PARAMETERS_VERSION 1
#define USB2SMARTCARD_PARAMETERS_MAX 7

struct USB2SmartCardParameters
{
	UBYTE Protocol; // 0 for T=0, 1 for T=1.
	UBYTE Length; // Five bytes for T=0, seven for T=1.
	UBYTE Data[USB2SMARTCARD_PARAMETERS_MAX]; // CCID parameter bytes, in wire order.
};

struct USB2SmartCardParametersIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2SmartCardParametersIFace *Self );
	ULONG APICALL (*Release)( struct USB2SmartCardParametersIFace *Self );
	void APICALL (*Expunge)( struct USB2SmartCardParametersIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2SmartCardParametersIFace *Self );

	// Obtain instance with ccid-instance. This command never activates the card.
	// On USB2SC_Okay, reply->Length is sizeof( *parameters ); parameters->Length
	// gives the wire byte count. reply also provides the card state and reader error.
	LONG APICALL (*GetParameters)( struct USB2SmartCardParametersIFace *Self, ULONG unit,
		ULONG instance, ULONG slot, struct USB2SmartCardParameters *parameters, struct USB2SmartCardReply *reply );
};

#endif
