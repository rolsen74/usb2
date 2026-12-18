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
#define AUDIO_ENDPOINT_PEAK_HISTORY 8U
#define AUDIO_USB_REQUESTS 3
#define AUDIO_WRITE_REQUESTS AUDIO_MAX_QUEUED_WRITES
#define AUDIO_WRITE_WARMUP ( 1UL << 31 )
#define AUDIO_XHCI_PACKET_COUNT 254U
#define AUDIO_CLOCK_PROBE_LIMIT 4U
#define AUDIO_CLOCK_RANGE_LIMIT 32U
#define AUDIO_CLOCK_PATH_LIMIT 16U
#define AUDIO_READ_TIMEOUT ( 5U * 1000000U )
#define AUDIO_FEEDBACK_TIMEOUT 1000000U
#define AUDIO_EMPTY_BATCH_LIMIT 4
#define AUDIO_IO_ABORT 0x80
#define AUDIO_PROTOCOL_UAC2 0x20
#define AUDIO_PROTOCOL_UAC3 0x30
#define AUDIO_PROTOCOL_UAC4 0x40
#define AUDIO_BADD_RATE 48000U
#define AUDIO_UAC2_PCM_CHANNELS 31U
#define AUDIO_FU_AUTOMATIC_GAIN 7U
#define AUDIO_FU_INPUT_GAIN 0x0bU
#define AUDIO_ENCODING_AT_PREFERRED_RATE 1U
#define AUDIO_ENCODING_AT_ANY_RATE 2U
#define AUDIO_ENCODING_INTEGER_DEFAULT (~0U)

struct AudioUnit;
struct AudioBase;
struct AudioClockGate;
struct AudioUAC4CommitFailure;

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
	U8 PortReserved;
	U8 Configuration;
	U8 SerialAmbiguous;
	U8 NativePCM;
};

struct AudioBase
{
	struct Library Library;
	U16 Pad;
	PTR SegList;
	struct AudioContext *Context;
	struct SignalSemaphore Semaphore;
	struct SignalSemaphore ControlSemaphore;
	struct AudioClockGate *ClockGates;
	struct AudioUAC4CommitFailure *CommitFailures;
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

struct AudioWriteBatch
{
	U32 Owners;
	BOOL DeviceAttenuated;
	U16 Source[AUDIO_PACKET_COUNT][AUDIO_WRITE_REQUESTS];
	U16 MasterPeak[AUDIO_PACKET_COUNT];
	U16 Wire[AUDIO_PACKET_COUNT];
	U16 Payload[AUDIO_PACKET_COUNT];
	U16 Lengths[AUDIO_PACKET_COUNT];
};

struct AudioClockGate
{
	struct AudioClockGate *Next;
	struct SignalSemaphore Lock;
	USB2_ID Device;
	U32 Users;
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
	U16 Entity;
	U8 Writable;
	U8 Validity;
	U8 HasSelector;
	U8 RangeValues;
	U16 Selector;
	U16 SelectorPins;
	U16 SelectorPin;
	U16 Selectors[AUDIO_CLOCK_PATH_LIMIT];
	U16 SelectedPins[AUDIO_CLOCK_PATH_LIMIT];
	U8 SelectorCount;
	U8 MultiplierCount;
	U8 SelectorWritable;
	U8 SourceCaps;
	U8 SelectorCaps;
};

struct AudioImplicitSource
{
	U32 Numerator;
	U32 Denominator;
	U8 Interface;
	U16 Entity;
	U8 Endpoint;
};

#define AUDIO_UAC4_MUTE 2
#define AUDIO_UAC4_GAIN 3
#define AUDIO_UAC4_AUTOMATIC_GAIN 8
#define AUDIO_UAC4_CAP_CUR 1U
#define AUDIO_UAC4_CAP_NEXT 2U
#define AUDIO_UAC4_COMMIT_GROUP_DESCRIPTOR 0x0012U

struct AudioUAC4Address
{
	U16 Entity;
	U16 Selector;
	U16 Channel;
	U8 Interface;
	U8 Pin;
};

struct AudioUAC4Change
{
	struct AudioUAC4Address Address;
	U8 Value[4];
	U8 Previous[4];
	U8 Width;
	U8 Changed;
};

struct AudioUAC4Feature
{
	U16 Entity;
	U16 Channel;
	U8 Interface;
	U8 Selector;
	U8 Writable;
};

struct AudioUAC4Format
{
	U16 Terminal;
	U16 StartDelay;
	U16 StartUnits;
	U16 FormatCode;
	U16 ControlBytes;
	U16 AuxiliaryProtocols;
	U32 RateCount;
	U32 PositionMask;
	U32 ClusterSignature;
	struct AudioClockRange Rates[AUDIO_CLOCK_RANGE_LIMIT];
	U8 Controls;
	U8 PCM;
	U8 Bytes;
	U8 Bits;
	U8 Channels;
};

struct AudioReadBatch
{
	U16 PacketLengths[AUDIO_PACKET_COUNT];
	U32 Packet;
	U32 Offset;
	U32 Bytes;
	U32 Missed;
	S8 Error;
	U8 Pending;
	U8 GapBefore;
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
	struct MsgPort *ClockPort;
	struct TimeRequest *ClockTimer;
	struct AudioClockGate *ClockGate;
	struct IOStdReq *ReadActive;
	struct IOStdReq *RawActive;
	struct IOStdReq *ClockWatch;
	struct AudioClockEvent ClockEvent;
	struct AudioUSBPackets RawPackets;
	U16 RawLengths[AUDIO_PACKET_COUNT];
	struct AudioUnit *ImplicitInput;
	struct AudioUnit *ImplicitOutput;
	struct AudioImplicitSource *ImplicitSources;
	const struct AudioImplicitSource *ImplicitFilter;
	struct AudioImplicitSource ImplicitRequest;
	const U8 *RateDescriptor;
	const U8 *ParseNext;
	struct AudioWrite Writes[AUDIO_WRITE_REQUESTS];
	struct AudioWriteBatch WriteBatches[AUDIO_USB_REQUESTS];
	struct AudioReadBatch Reads[AUDIO_USB_REQUESTS];
	struct AudioFormat Format;
	struct AudioChannelLayout Layout;
	struct AudioEndpoint Endpoint;
	char PortID[AUDIO_ENDPOINT_ID_SIZE];
	struct AudioGain Gain;
	U32 UnitNr;
	U32 ReconnectRate;
	U32 DataUsed;
	U32 PacketBytes;
	U32 PacketCount;
	U32 IntervalUS;
	U32 Controller;
	U32 SingleSplitRate;
	U32 LockIntervals;
	U16 LockDelay;
	U8 LockDelayUnits;
	U32 ReadHead;
	U32 ReadCount;
	U32 ReadSlots;
	U32 WriteHead;
	U32 WriteCount;
	U32 WriteSlot;
	U32 EmptyBatches;
	U32 EmptyFailedPackets;
	U32 WritePhase;
	U32 LastPlaybackVolume;
	U32 EndpointLevel;
	U32 EndpointPeak;
	U32 EndpointPeaks[AUDIO_ENDPOINT_PEAK_HISTORY];
	U32 FeedbackRate;
	U32 FeedbackPhase;
	U32 FeedbackAge;
	U32 ImplicitRate;
	U32 ImplicitTarget;
	U32 ImplicitSourceCount;
	U16 FeedbackPacketLength;
	U16 CommitGroup;
	U32 ClockKeys[AUDIO_CLOCK_PROBE_LIMIT];
	U32 ClockRates[AUDIO_CLOCK_PROBE_LIMIT];
	U8 ClockProbeValid[AUDIO_CLOCK_PROBE_LIMIT];
	U32 ClockProbes;
	struct AudioClockRange ClockRanges[AUDIO_CLOCK_RANGE_LIMIT];
	U32 ClockRangeCount;
	U32 ASRateCount;
	struct AudioClockRange ASRates[AUDIO_CLOCK_RANGE_LIMIT];
	U32 ClockOriginalSourceRate;
	U32 ClockRecoveryRate;
	U32 ClockRecoveryEncoding;
	U32 ClockRecoveryChannels;
	U32 ClockRecoveryPositions;
	U32 ClockRecoveryBits;
	U32 ClockRecoveryCluster;
	U32 ClusterSignature;
	U64 ClockRecoveryFormatCode;
	U8 ClockRecoveryAlt;
	U64 StreamFormats;
	U64 StreamFormatCode;
	U64 FormatPreference;
	U8 *WriteScratch;
	U16 ControlBytes;
	U16 AuxiliaryProtocols;
	struct AudioClockPath Clock;
	U8 InterfaceNr;
	U8 StreamControls;
	U8 BADDInterface;
	U8 Protocol;
	U8 AltNr;
	U8 DefaultAlt;
	U8 EndPoint;
	U8 FeedbackEndpoint;
	U8 FeedbackBytes;
	U8 FeedbackPending;
	U8 ImplicitAddress;
	U8 ImplicitSource;
	U8 ImplicitRunning;
	U8 ImplicitFailed;
	U8 Detached;
	U8 ReadDiscontinuity;
	U8 ReadStarved;
	U8 ResetStream;
	U8 IOStarted;
	U8 ActiveAlt;
	U8 FrequencyControl;
	U8 RateIndex;
	U8 RatePending;
	U8 RateValid;
	U8 ClockDirty;
	U8 ClockFault;
	U8 ClockTimerOpen;
	U8 ClockTimerPending;
	U8 BADD;
	U16 TerminalLink;
	U8 GainInterface;
	U8 GainEntity;
	U8 GainChannel;
	U8 GainValid;
	U8 GainWritable;
	U8 MuteInterface;
	U8 MuteEntity;
	U8 MuteWritable;
	U8 ChannelControlInterface;
	U32 ChannelMuteWritable;
	U32 ChannelGainWritable;
	U32 AutomaticGainWritable;
	U8 AutomaticGainEntity[AUDIO_UAC2_PCM_CHANNELS + 1];
	U32 InputGainWritable;
	U8 InputGainEntity[AUDIO_UAC2_PCM_CHANNELS + 1];
	U8 ChannelMuteEntity[AUDIO_UAC2_PCM_CHANNELS];
	U8 ChannelGainEntity[AUDIO_UAC2_PCM_CHANNELS];
};

SEC_CODE U32 Audio_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
SEC_CODE S32 Audio_CreateDevice( struct AudioContext *ctx );
SEC_CODE struct AudioUnit *Audio_Alloc( struct AudioContext *ctx, struct USB2_DriverMessage *msg );
SEC_CODE void Audio_Free( struct AudioUnit *unit );
#define AUDIO_CLOCK_ENTITIES(unit) ( ( (unit)->Protocol >= AUDIO_PROTOCOL_UAC2 ) && ( ! (unit)->BADD ) )

SEC_CODE const U8 *Audio_ControlInterface( const struct AudioUnit *unit, U32 size, U32 *streams );
SEC_CODE U32 Audio_ControlTransfer( struct AudioUnit *unit, U8 request, U16 value, U16 index,
	U32 read, U8 *buffer, U16 length );
SEC_CODE U32 Audio_UAC4Command( struct AudioUnit *unit, U8 interface, U16 entity, U16 selector,
	U16 attribute, U32 read, U8 *buffer, U16 length );
SEC_CODE U32 Audio_UAC4AddressControl( struct AudioUnit *unit, const struct AudioUAC4Address *address,
	U16 attribute, U32 read, U8 *buffer, U16 length, const struct IOStdReq *ioreq );
SEC_CODE S32 Audio_UAC4SetControl( struct AudioUnit *unit, const struct AudioUAC4Address *address,
	U8 caps, U8 *value, U16 length, const struct IOStdReq *ioreq );
SEC_CODE S32 Audio_UAC4SetChanges( struct AudioUnit *unit, struct AudioUAC4Change *changes,
	U32 count, const struct IOStdReq *ioreq );
SEC_CODE void Audio_UAC4FeatureBatch( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_UAC4SelectCommitGroup( struct AudioUnit *unit, struct IOStdReq *ioreq, U16 *selection );
SEC_CODE U32 Audio_UAC4FeatureControl( struct AudioUnit *unit, const struct AudioUAC4Feature *feature,
	U16 attribute, U32 read, U8 *buffer, U16 length, const struct IOStdReq *ioreq );
SEC_CODE S32 Audio_UAC4FindFeature( struct AudioUnit *unit, struct AudioUAC4Feature *feature, const struct IOStdReq *ioreq );
SEC_CODE void Audio_UAC4FeatureCommand( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioGainRanges *result );
SEC_CODE U8 *Audio_UAC4Descriptor( struct AudioUnit *unit, U8 interface, U16 id );
SEC_CODE U32 Audio_UAC3Channels( struct AudioUnit *unit, U32 size, U16 cluster );
SEC_CODE S32 Audio_UAC3Wake( struct AudioUnit *unit, const U8 *control, const U8 *limit, U16 terminal );
SEC_CODE S32 Audio_WakeDomain( struct AudioUnit *unit, U8 interface, U16 entity, U16 selector,
	const U8 *delays, U32 maxState );
SEC_CODE S32 Audio_UAC4Clock( struct AudioUnit *unit, U32 size, U16 terminal, struct AudioClockPath *clock );
SEC_CODE S32 Audio_UAC4Format( struct AudioUnit *unit, U32 size, const U8 *descriptors, const U8 *end,
	U8 alt, U8 endpoint, struct AudioUAC4Format *format );
SEC_CODE S32 Audio_BADD_Function( struct AudioUnit *unit, U32 size );
SEC_CODE void Audio_BADD_Format( U32 packet, U8 *channels, U32 *bytes );
SEC_CODE S32 Audio_BADD_Wake( struct AudioUnit *unit );
SEC_CODE S32 Audio_Configure( struct AudioUnit *unit, U32 encoding, U8 alternate, U32 rate, const struct IOStdReq *ioreq );
SEC_CODE void Audio_PrimeStream( struct AudioUnit *unit );
SEC_CODE S32 Audio_ValidAlternate( struct AudioUnit *unit );
SEC_CODE S32 Audio_ClockSourceReady( struct AudioUnit *unit );
SEC_CODE S32 Audio_ClockStreamReady( struct AudioUnit *unit );
SEC_CODE S32 Audio_IdleAlternate( struct AudioUnit *unit );
SEC_CODE void Audio_Main( struct AudioUnit *unit );
SEC_CODE S32 Audio_Parse( struct AudioUnit *unit, U32 wanted, U8 alternate, U32 preferred );
SEC_CODE U32 Audio_ProbeEncodings( struct AudioUnit *unit );
SEC_CODE U32 Audio_EncodingOptions( struct AudioUnit *unit, U32 encoding, U8 alternate, U32 rate );
SEC_CODE S32 Audio_FindClock( struct AudioUnit *unit, U32 config_size, U16 terminal, U8 endpoint, struct AudioClockPath *clock_path );
SEC_CODE S32 Audio_ClockRatio( struct AudioUnit *unit, U8 interface, const U8 *entities, U32 count, struct AudioClockPath *clock_path );
SEC_CODE S32 Audio_ClockScaleRate( U32 rate, U32 numerator, U32 denominator, U32 *result );
SEC_CODE S32 Audio_ClockScaleRange( struct AudioUnit *unit, struct AudioClockRange *range );
SEC_CODE S32 Audio_ReadClockSourceRate( struct AudioUnit *unit, const struct AudioClockPath *clock_path, U32 *value );
SEC_CODE U32 Audio_ClockEffectiveRate( struct AudioUnit *unit, U32 source_rate );
SEC_CODE U32 Audio_ClockRate( struct AudioUnit *unit );
SEC_CODE S32 Audio_CurrentClockPath( struct AudioUnit *unit, struct AudioClockPath *clock_path );
SEC_CODE void Audio_QueryClockRate( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_ClockSelector( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioClockSelector *result );
SEC_CODE void Audio_ClockValidity( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE U32 Audio_EntityControl( struct AudioUnit *unit, U8 interface, U16 entity,
	U16 selector, U8 request, U32 read, U8 *buffer, U16 length );
SEC_CODE void Audio_ClockRanges( struct AudioUnit *unit );
SEC_CODE void Audio_ClockEndpointRates( struct AudioUnit *unit, struct AudioEndpoint *endpoint );
SEC_CODE S32 Audio_AlternateRate( const struct AudioUnit *unit, U32 rate );
SEC_CODE S32 Audio_ClockSupportsRate( struct AudioUnit *unit, U32 rate );
SEC_CODE S32 Audio_ClockSetRate( struct AudioUnit *unit, U32 rate, const struct IOStdReq *ioreq );
SEC_CODE struct AudioClockGate *Audio_ClockGateObtain( struct AudioUnit *unit );
SEC_CODE void Audio_ClockGateRelease( struct AudioUnit *unit );
SEC_CODE S32 Audio_ClockGuard( struct AudioUnit *unit, const struct AudioClockPath *clock, S32 selector, S32 prepare );
SEC_CODE void Audio_ClockInvalidatePeers( struct AudioUnit *unit, S32 shared );
SEC_CODE S32 Audio_ClockUsable( struct AudioUnit *unit, const struct AudioClockPath *clock );
SEC_CODE S32 Audio_ClockMonitorInit( struct AudioUnit *unit );
SEC_CODE void Audio_ClockMonitorFree( struct AudioUnit *unit );
SEC_CODE void Audio_ClockMonitor( struct AudioUnit *unit, U32 signals );
SEC_CODE void Audio_ClockNotify( struct AudioUnit *unit, U32 state, U32 rate );
SEC_CODE S32 Audio_ClockWatch( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_ClockWatchStop( struct AudioUnit *unit, S32 error );
SEC_CODE S32 Audio_ClockRestore( struct AudioUnit *unit );
SEC_CODE S32 Audio_Frequency( struct AudioUnit *unit, U32 sample_rate, const struct IOStdReq *request );
SEC_CODE void Audio_EndpointInit( struct AudioUnit *unit );
SEC_CODE void Audio_EndpointList( struct AudioBase *base, struct IOStdReq *ioreq );
SEC_CODE void Audio_CopyEndpoint( struct AudioUnit *unit, struct AudioEndpoint *entry );
SEC_CODE S32 Audio_SameEndpointID( const char *left, const char *right );
SEC_CODE void Audio_EndpointLevel( struct AudioBase *base, struct IOStdReq *ioreq );
SEC_CODE void Audio_ScalePCM( U8 *data, U32 length, U32 encoding, U32 sampleBytes, U32 gain );
SEC_CODE void Audio_EndpointPeak( struct AudioUnit *unit, U32 peak );
SEC_CODE S32 Audio_EndpointFind( struct AudioBase *base, const char *id, struct AudioUnit **selected );
SEC_CODE S32 Audio_EndpointOpen( struct AudioBase *base, struct IORequest *ioreq, struct AudioUnit **selected );
SEC_CODE void Audio_EndpointRates( struct AudioUnit *unit, struct AudioEndpoint *endpoint );
SEC_CODE S32 Audio_Rate_Valid( struct AudioUnit *unit, U32 sample_rate );
SEC_CODE void Audio_FindGain( struct AudioUnit *unit, U32 configSize );
SEC_CODE S32 Audio_GainValue( const U8 *data );
SEC_CODE void Audio_GainRanges( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_GainCommand( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_MuteCommand( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioMute *mute );
SEC_CODE void Audio_ChannelControl( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioGainRanges *result );
SEC_CODE S32 Audio_ReadGainRanges( struct AudioUnit *unit, U8 interface, U8 entity, U16 selector, struct AudioGainRanges *gain );
SEC_CODE S32 Audio_Read_Prepare( struct AudioUnit *unit );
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
SEC_CODE void Audio_ProbeImplicit( struct AudioUnit *unit );
SEC_CODE S32 Audio_ImplicitMatches( const struct AudioImplicitSource *source,
	const struct AudioClockPath *clock, U8 endpoint, S32 implicit );
SEC_CODE S32 Audio_ImplicitAvailable( const struct AudioUnit *unit, U32 size, U8 address );
SEC_CODE void Audio_ImplicitService( struct AudioUnit *unit );
SEC_CODE S32 Audio_ImplicitRate( struct AudioUnit *unit );
SEC_CODE void Audio_ImplicitPublish( struct AudioUnit *unit, U32 bytes );
SEC_CODE void Audio_ImplicitDisconnect( struct AudioUnit *unit );
SEC_CODE void Audio_Feedback_Start( struct AudioUnit *unit );
SEC_CODE void Audio_Feedback_Done( struct AudioUnit *unit );
SEC_CODE void Audio_Feedback_Stop( struct AudioUnit *unit );
SEC_CODE U32 Audio_Feedback_Packet( struct AudioUnit *unit, const U8 *source, U8 *dest, U32 frames, U32 nominal );
SEC_CODE U32 Audio_StreamSampleBytes( U32 encoding );

static inline U32
Audio_StreamFrameBytes( const struct AudioFormat *format )
{
	return ( Audio_StreamSampleBytes( format->Encoding ) * format->Channels );
}

static inline S32
Audio_ClockRecoveryFormatMatches( const struct AudioUnit *unit )
{
	return ( ( unit->Format.Channels == unit->ClockRecoveryChannels ) &&
		( unit->Layout.PositionMask == unit->ClockRecoveryPositions ) &&
		( unit->Format.BitsPerSample == unit->ClockRecoveryBits ) &&
		( unit->StreamFormatCode == unit->ClockRecoveryFormatCode ) &&
		( unit->ClusterSignature == unit->ClockRecoveryCluster ) );
}

static inline U32
Audio_FramesPerInterval( const struct AudioUnit *unit )
{
	U32 header;
	U32 frame;

	header = unit->ControlBytes ? 4 : 0;

	frame = Audio_StreamFrameBytes( &unit->Format );

	return ( ( frame && unit->Format.PacketBytes > header ) ? ( unit->Format.PacketBytes - header ) / frame : 0 );
}

SEC_CODE void Audio_Begin( struct AudioUnit *unit );
SEC_CODE void Audio_SetEncoding( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE S32 Audio_RawStart( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE void Audio_RawDone( struct AudioUnit *unit );
SEC_CODE void Audio_RawStop( struct AudioUnit *unit, S32 error );
SEC_CODE void Audio_GetUSBFormat( struct AudioUnit *unit, struct IOStdReq *ioreq );
SEC_CODE U32 Audio_StreamEncoding( U8 format, U32 bytes, U32 bits );
SEC_CODE U32 Audio_CapturePacket( struct AudioUnit *unit, U8 *data, U32 bytes, U32 frame );
SEC_CODE U32 Audio_FeedbackFrames( struct AudioUnit *unit, U32 nominal );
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
