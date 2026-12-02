/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DRIVERS_AUDIO_AUDIO_H
#define DRIVERS_AUDIO_AUDIO_H

#include <interfaces/usb2unitidentity.h>

#include "AudioDevice.h"

#define AUDIO_PACKET_COUNT 256
#define AUDIO_BATCH_US 32000U
#define AUDIO_WRITE_BATCH_US 16000U
#define AUDIO_USB_REQUESTS 3
#define AUDIO_WRITE_REQUESTS AUDIO_MAX_QUEUED_WRITES
#define AUDIO_XHCI_PACKET_COUNT 254U
#define AUDIO_CLOCK_PROBE_LIMIT 4U
#define AUDIO_CLOCK_RANGE_LIMIT 32U
#define AUDIO_CLOCK_PATH_LIMIT 16U
#define AUDIO_READ_TIMEOUT ( 5U * 1000000U )
#define AUDIO_FEEDBACK_TIMEOUT 1000000U
#define AUDIO_EMPTY_BATCH_LIMIT 4
#define AUDIO_IO_ABORT 0x80
#define AUDIO_PROTOCOL_UAC2 0x20
#define AUDIO_UAC2_PCM_CHANNELS 2U
#define AUDIO_FU_AUTOMATIC_GAIN 7U
#define AUDIO_FU_INPUT_GAIN 0x0bU
#define AUDIO_ENCODING_AT_PREFERRED_RATE 1U
#define AUDIO_ENCODING_AT_ANY_RATE 2U

struct AudioUnit;
struct AudioBase;

struct AudioContext
{
	struct USB2IFace *IUSB2;
	struct SignalSemaphore Lock;
	struct AudioBase *Device;
};

struct AudioDriverBase
{
	struct Library Library;
	PTR SegList;
	struct AudioContext Context;
};

struct AudioSlot
{
	struct AudioUnit *Unit;
	struct USB2UnitIdentity Identity;
	U32 Rate;
	U32 Channels;
	U8 Open;
	U8 NoReconnect;
	U8 OpenDetached;
	U8 NativePCM;
};

struct AudioBase
{
	struct Library Library;
	U16 Pad;
	PTR SegList;
	struct AudioContext *Context;
	struct SignalSemaphore Semaphore;
	struct AudioSlot Slots[AUDIO_NATIVE_MAX_UNITS];
};

struct AudioWrite
{
	struct IOStdReq *Request;
	U32 Queued;
	U32 Done;
	U32 Actual;
	U32 GapUS;
};

struct AudioClockRange
{
	U32 Minimum;
	U32 Maximum;
	U32 Resolution;
};

struct AudioClockPath
{
	U32 Numerator;
	U32 Denominator;
	U8 Interface;
	U8 Entity;
	U8 Writable;
	U8 Validity;
	U8 HasSelector;
};

struct AudioReadBatch
{
	U16 PacketLengths[AUDIO_PACKET_COUNT];
	U32 Offset;
	U32 Bytes;
	U32 Missed;
	S8 Error;
	U8 Pending;
};

struct AudioUnit
{
	struct AudioContext *Context;
	struct AudioBase *Base;
	struct USB2_DriverMessage *StartMsg;
	struct USB2_Register *Register;
	struct USB2_EPResource *Stream;
	struct USB2_EPResource *Feedback;
	struct MsgPort *BeginPort;
	struct IOStdReq *ReadActive;
	const U8 *RateDescriptor;
	const U8 *ParseNext;
	struct AudioWrite Writes[AUDIO_WRITE_REQUESTS];
	struct AudioWrite *WriteOwners[AUDIO_USB_REQUESTS];
	struct AudioReadBatch Reads[AUDIO_USB_REQUESTS];
	struct AudioFormat Format;
	struct AudioEndpoint Endpoint;
	char PortID[AUDIO_ENDPOINT_ID_SIZE];
	struct AudioGain Gain;
	U32 UnitNr;
	U32 ReconnectRate;
	U32 DataUsed;
	U32 PacketBytes;
	U32 PacketCount;
	U32 IntervalUS;
	U32 SingleSplitRate;
	U32 ReadHead;
	U32 ReadCount;
	U32 ReadSlots;
	U32 WriteHead;
	U32 WriteCount;
	U32 WriteSlot;
	U32 EmptyBatches;
	U32 EmptyFailedPackets;
	U32 WriteBytes[AUDIO_USB_REQUESTS];
	U32 WriteWireBytes[AUDIO_USB_REQUESTS];
	U32 WritePhase;
	U32 FeedbackRate;
	U32 FeedbackPhase;
	U32 FeedbackAge;
	U16 FeedbackPacketLength;
	U16 WritePacketLengths[AUDIO_USB_REQUESTS][AUDIO_PACKET_COUNT];
	U16 ClockKeys[AUDIO_CLOCK_PROBE_LIMIT];
	U32 ClockRates[AUDIO_CLOCK_PROBE_LIMIT];
	U8 ClockProbeValid[AUDIO_CLOCK_PROBE_LIMIT];
	U32 ClockProbes;
	struct AudioClockRange ClockRanges[AUDIO_CLOCK_RANGE_LIMIT];
	U32 ClockRangeCount;
	U32 ClockOriginalSourceRate;
	struct AudioClockPath Clock;
	U8 InterfaceNr;
	U8 Protocol;
	U8 AltNr;
	U8 DefaultAlt;
	U8 EndPoint;
	U8 FeedbackEndpoint;
	U8 FeedbackBytes;
	U8 FeedbackPending;
	U8 Detached;
	U8 ReadDiscontinuity;
	U8 ResetStream;
	U8 IOStarted;
	U8 ActiveAlt;
	U8 FrequencyControl;
	U8 RatePending;
	U8 RateValid;
	U8 TerminalLink;
	U8 GainInterface;
	U8 GainEntity;
	U8 GainChannel;
	U8 GainValid;
	U8 MuteInterface;
	U8 MuteEntity;
	U8 MuteWritable;
	U8 ChannelControlInterface;
	U8 ChannelMuteWritable;
	U8 ChannelGainWritable;
	U8 AutomaticGainWritable;
	U8 AutomaticGainEntity[AUDIO_UAC2_PCM_CHANNELS + 1];
	U8 InputGainWritable;
	U8 InputGainEntity[AUDIO_UAC2_PCM_CHANNELS + 1];
	U8 ChannelMuteEntity[AUDIO_UAC2_PCM_CHANNELS];
	U8 ChannelGainEntity[AUDIO_UAC2_PCM_CHANNELS];
};

SEC_CODE U32 Audio_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
SEC_CODE S32 Audio_CreateDevice( struct AudioContext *ctx );
SEC_CODE struct AudioUnit *Audio_Alloc( struct AudioContext *ctx, struct USB2_DriverMessage *msg );
SEC_CODE void Audio_Free( struct AudioUnit *unit );
SEC_CODE S32 Audio_Configure( struct AudioUnit *unit, U32 encoding, U8 alternate, U32 rate );
SEC_CODE S32 Audio_IdleAlternate( struct AudioUnit *unit );
SEC_CODE void Audio_Main( struct AudioUnit *unit );
SEC_CODE S32 Audio_Parse( struct AudioUnit *unit, U32 wanted, U8 alternate, U32 preferred );
SEC_CODE U32 Audio_ProbeEncodings( struct AudioUnit *unit );
SEC_CODE U32 Audio_EncodingOptions( struct AudioUnit *unit, U32 encoding, U32 rate );
SEC_CODE S32 Audio_FindClock( struct AudioUnit *unit, U32 config_size, U8 terminal, U8 endpoint, struct AudioClockPath *clock_path );
SEC_CODE S32 Audio_ClockRatio( struct AudioUnit *unit, U8 interface, const U8 *entities, U32 count, struct AudioClockPath *clock_path );
SEC_CODE S32 Audio_ClockScaleRate( U32 rate, U32 numerator, U32 denominator, U32 *result );
SEC_CODE S32 Audio_ClockScaleRange( struct AudioUnit *unit, struct AudioClockRange *range );
SEC_CODE S32 Audio_ReadClockSourceRate( struct AudioUnit *unit, const struct AudioClockPath *clock_path, U32 *value );
SEC_CODE U32 Audio_ClockEffectiveRate( struct AudioUnit *unit, U32 source_rate );
SEC_CODE U32 Audio_ClockRate( struct AudioUnit *unit );
SEC_CODE void Audio_QueryClockRate( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_ClockValidity( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE U32 Audio_EntityControl( struct AudioUnit *unit, U8 interface, U8 entity,
	U16 selector, U8 request, U32 read, U8 *buffer, U16 length );
SEC_CODE void Audio_ClockRanges( struct AudioUnit *unit );
SEC_CODE void Audio_ClockEndpointRates( struct AudioUnit *unit );
SEC_CODE S32 Audio_ClockSupportsRate( struct AudioUnit *unit, U32 rate );
SEC_CODE S32 Audio_ClockSetRate( struct AudioUnit *unit, U32 rate );
SEC_CODE S32 Audio_ClockRestore( struct AudioUnit *unit );
SEC_CODE S32 Audio_Frequency( struct AudioUnit *unit, U32 sample_rate );
SEC_CODE void Audio_EndpointInit( struct AudioUnit *unit );
SEC_CODE void Audio_EndpointList( struct AudioBase *base, struct IOStdReq *ioreq );
SEC_CODE void Audio_CopyEndpoint( struct AudioUnit *unit, struct AudioEndpoint *entry );
SEC_CODE S32 Audio_EndpointFind( struct AudioBase *base, const char *id, struct AudioUnit **selected );
SEC_CODE S32 Audio_EndpointOpen( struct AudioBase *base, struct IORequest *ioreq, struct AudioUnit **selected );
SEC_CODE void Audio_EndpointRates( struct AudioUnit *unit );
SEC_CODE S32 Audio_Rate_Valid( struct AudioUnit *unit, U32 sample_rate );
SEC_CODE void Audio_FindGain( struct AudioUnit *unit, U32 configSize );
SEC_CODE S32 Audio_GainValue( const U8 *data );
SEC_CODE void Audio_GainRanges( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_GainCommand( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_MuteCommand( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_ChannelControl( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioGainRanges *result );
SEC_CODE S32 Audio_ReadGainRanges( struct AudioUnit *unit, U8 interface, U8 entity, U16 selector, struct AudioGainRanges *gain );
SEC_CODE void Audio_Read_Start( struct AudioUnit *unit );
SEC_CODE void Audio_Read_Done( struct AudioUnit *unit );
SEC_CODE S8 Audio_Read_Reply( struct AudioUnit *unit, S8 error );
SEC_CODE void Audio_Read_Buffered( struct AudioUnit *unit );
SEC_CODE void Audio_Read_Stop( struct AudioUnit *unit );
SEC_CODE void Audio_Write_Start( struct AudioUnit *unit );
SEC_CODE void Audio_Write_Done( struct AudioUnit *unit );
SEC_CODE S8 Audio_Write_Reply( struct AudioUnit *unit, S8 error );
SEC_CODE void Audio_Write_Stop( struct AudioUnit *unit, S8 error );
SEC_CODE void Audio_Write_Account( struct AudioUnit *unit, U32 slot );
SEC_CODE void Audio_Feedback_Start( struct AudioUnit *unit );
SEC_CODE void Audio_Feedback_Done( struct AudioUnit *unit );
SEC_CODE void Audio_Feedback_Stop( struct AudioUnit *unit );
SEC_CODE U32 Audio_Feedback_Packet( struct AudioUnit *unit, const U8 *source, U8 *dest, U32 frames, U32 nominal );
SEC_CODE void Audio_Begin( struct AudioUnit *unit );
SEC_CODE void Audio_SetEncoding( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_Abort( struct AudioUnit *unit );

SEC_CODE struct AudioBase *Audio_Manager_Init( struct AudioBase *base, PTR seglist, struct ExecIFace *IExec );
SEC_CODE U32 Audio_Manager_Obtain( struct DeviceManagerInterface *Self );
SEC_CODE U32 Audio_Manager_Release( struct DeviceManagerInterface *Self );
SEC_CODE S32 Audio_Manager_Open( struct DeviceManagerInterface *Self, struct IORequest *ioreq, U32 unitnr, U32 flags );
SEC_CODE PTR Audio_Manager_Close( struct DeviceManagerInterface *Self, struct IORequest *ioreq );
SEC_CODE PTR Audio_Manager_Expunge( struct DeviceManagerInterface *Self );
SEC_CODE void Audio_Manager_BeginIO( struct DeviceManagerInterface *Self, struct IOStdReq *ioreq );
SEC_CODE void Audio_Manager_AbortIO( struct DeviceManagerInterface *Self, struct IOStdReq *ioreq );

SEC_CODE struct AudioDriverBase *Driver_Init( PTR dummy, PTR seglist, struct ExecBase *sysbase );
SEC_CODE U32 Driver_Obtain( struct LibraryManagerInterface *Self );
SEC_CODE U32 Driver_Release( struct LibraryManagerInterface *Self );
SEC_CODE PTR Driver_Open( struct LibraryManagerInterface *Self, U32 version );
SEC_CODE PTR Driver_Close( struct LibraryManagerInterface *Self );
SEC_CODE PTR Driver_Expunge( struct LibraryManagerInterface *Self );
SEC_CODE U32 Driver_USB_Obtain( struct USB2DriverIFace *Self );
SEC_CODE U32 Driver_USB_Release( struct USB2DriverIFace *Self );

#endif
