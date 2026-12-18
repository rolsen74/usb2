/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2AUDIO_H
#define DEVICES_USB2AUDIO_H

#include <devices/usb2.h>
#include <exec/io.h>
#include <interfaces/usb2media.h>

#define AUDIO_DEVICE_NAME "usb2audio.device"
#define AUDIO_DEFAULT_VAR "USB2-AudioDefault"
#define AUDIO_DEFAULT_AUTO "automatic"
// Retain the open handle on detach, without binding it to a returning stream.
#define AUDIO_OPEN_NO_RECONNECT 1U
// Opt in to native PCM layouts and disable rebinding on detach.
#define AUDIO_OPEN_NATIVE_PCM 2U
#define AUDIO_CMD_QUERY 0x8000
// CMD_SET_RATE takes one native U32 in Hz while no read or write is active.
#define AUDIO_CMD_SET_RATE 0x8001
// GET_GAIN returns AudioGain. SET_GAIN takes one native S32 in 1/256 dB.
#define AUDIO_CMD_GET_GAIN 0x8002
#define AUDIO_CMD_SET_GAIN 0x8003
// CHECK_RATE validates a native U32 rate in Hz without changing the stream.
#define AUDIO_CMD_CHECK_RATE 0x8004
// QUEUE_WRITE can keep three writes outstanding from device revision 7.
// At revision 10, io_Offset returns the total detected USB gap in microseconds.
// CMD_RESET on an idle playback unit resets timing for a new series of writes.
#define AUDIO_CMD_QUEUE_WRITE 0x8005
#define AUDIO_THREE_WRITES_REVISION 7
#define AUDIO_OUTPUT_RECOVERY_REVISION 10
#define AUDIO_MAX_QUEUED_WRITES 3
// Query-unit command. io_Offset selects the enumeration version. io_Data points
// to a caller-owned array of AudioEndpoint records. io_Actual is the required
// byte count. A short buffer returns IOERR_BADLENGTH without copying records.
#define AUDIO_CMD_ENUM_ENDPOINTS 0x8006
// Like CMD_READ. On AUDIO_ERR_SHORT_READ, io_Offset is the duration in
// microseconds of known lost intervals following the valid PCM. A zero
// offset reports an unknown gap duration. io_Actual may be zero.
#define AUDIO_CMD_READ_TIMED 0x8007
#define AUDIO_TIMED_READ_REVISION 9
// On an open output, io_Data points to AudioPlaybackInfo.
#define AUDIO_CMD_GET_PLAYBACK_INFO 0x8008
// Flags returned in io_Offset by AUDIO_CMD_GET_PLAYBACK_INFO.
#define AUDIO_PLAYBACK_DEVICE_VOLUME ( 1UL << 0 )
// On an open stream, io_Data points to AudioEndpoint.
#define AUDIO_CMD_QUERY_ENDPOINT 0x8009
// On an idle native handle, select a layout before the first transfer.
// io_Data points to a native U32 encoding. io_Offset is a preferred rate
// in Hz or zero. Query the active format to read back the selected rate.
#define AUDIO_CMD_SET_ENCODING 0x800a
// On an open UAC2 stream, return native U32 0 (invalid) or 1 (valid).
#define AUDIO_CMD_GET_CLOCK_VALIDITY 0x800b
// GET_MUTE returns AudioMute. SET_MUTE takes one U8 (0 or 1).
// Both require no active client read or write. On UAC4, drain the USB
// capture queue with CMD_RESET first. UAC4 writes use CUR or NEXT and
// COMMIT, then read back CUR. An abort after COMMIT can leave hardware changed.
#define AUDIO_CMD_GET_MUTE 0x800c
#define AUDIO_CMD_SET_MUTE 0x800d
// On a supported idle USB Audio unit, io_Data points to an AudioGainRanges
// buffer of at least its header size. io_Actual is the valid byte count on
// success, or the required byte count on IOERR_BADLENGTH when the header fits
// but the subranges do not. UAC4 supports up to AUDIO_GAIN_MAX_RANGES entries
// here. The primary gain commands can use a larger device range list.
#define AUDIO_CMD_GET_GAIN_RANGES 0x800e
// On an idle UAC2 stream, return the live terminal clock rate as a native U32 in Hz.
// The result includes any Clock Multipliers on the selected path.
#define AUDIO_CMD_GET_CLOCK_RATE 0x800f
// On a supported idle USB Audio unit, io_Offset selects a PCM channel (1-based), and
// io_Data points to one U8 receiving 0 (unmuted) or 1 (muted).
#define AUDIO_CMD_GET_CHANNEL_MUTE 0x8010
// On a supported idle USB Audio unit, io_Offset selects a PCM channel (1-based), and
// io_Data receives a native S32 in 1/256 dB or AUDIO_GAIN_SILENCE.
#define AUDIO_CMD_GET_CHANNEL_GAIN 0x8011
// Channel setters use a 1-based io_Offset and take one U8 (0 or 1) or
// one native S32 (1/256 dB or AUDIO_GAIN_SILENCE). io_Actual reports the
// input byte count after a matching readback. A failure after the USB SET
// can leave the hardware changed. Query the channel to confirm its state.
#define AUDIO_CMD_SET_CHANNEL_MUTE 0x8012
#define AUDIO_CMD_SET_CHANNEL_GAIN 0x8013
// Same buffer contract as GET_GAIN_RANGES, with a 1-based io_Offset.
#define AUDIO_CMD_GET_CHANNEL_GAIN_RANGES 0x8014
// On an idle UAC2 PCM capture unit, io_Offset selects master 0 or a 1-based
// PCM channel. io_Data points to one U8 (0 off, 1 on). io_Length must be
// at least one, and io_Actual is one on success. SET confirms via GET.
#define AUDIO_CMD_GET_AUTOMATIC_GAIN 0x8015
#define AUDIO_CMD_SET_AUTOMATIC_GAIN 0x8016
// UAC2 PCM capture Input Gain, using master 0 or a 1-based PCM channel.
// GET/SET use one native S32 in 1/256 dB, from -32767 to 32767.
// SET validates RANGE and confirms via GET. A failed readback may follow a write.
// GET_RANGES has the same buffer contract as GET_GAIN_RANGES.
#define AUDIO_CMD_GET_INPUT_GAIN 0x8017
#define AUDIO_CMD_SET_INPUT_GAIN 0x8018
#define AUDIO_CMD_GET_INPUT_GAIN_RANGES 0x8019
#define AUDIO_GAIN_MAX_RANGES 32U
#define AUDIO_GAIN_SILENCE (-32768)
// On an open stream, io_Data points to the active alternate's AudioChannelLayout.
#define AUDIO_CMD_GET_CHANNEL_LAYOUT 0x801a
// GET returns AudioClockSelector. SET takes one native U32 with a one-based pin.
#define AUDIO_CMD_GET_CLOCK_SELECTOR 0x801b
#define AUDIO_CMD_SET_CLOCK_SELECTOR 0x801c
// On an idle open UAC4 stream, supply a native U16 CommitGroup descriptor
// ID for subsequent writes that can use NEXT. io_Length and successful
// io_Actual are two. Zero restores the default scope. Close clears the selection.
#define AUDIO_CMD_SET_UAC4_COMMIT_GROUP 0x801d
// Atomically stage the array of Feature Unit changes on an idle UAC4 stream.
// io_Length is the array size in bytes. io_Actual is the same on success.
#define AUDIO_CMD_SET_UAC4_FEATURE_BATCH 0x801e
// Native USB stream format and alternate selection. Only a native PCM open
// may select these modes. Alternate zero asks the driver to choose.
#define AUDIO_CMD_GET_USB_FORMAT 0x801f
#define AUDIO_CMD_SET_USB_FORMAT 0x8020
#define AUDIO_CMD_USB_PACKETS 0x8021
#define AUDIO_CMD_WAIT_CLOCK_EVENT 0x8022
// Query-unit commands for live integer PCM volume and mute on a USB endpoint.
#define AUDIO_CMD_GET_ENDPOINT_LEVEL 0x8023
#define AUDIO_CMD_SET_ENDPOINT_LEVEL 0x8024
// Query-unit command from a DOS process. Request startup using saved settings.
// Optional data lists explicit outputs or requests fresh automatic discovery.
#define AUDIO_CMD_START_MIXER 0x8025
struct AudioUSBFormat
{
	U32 Encoding;
	U32 SampleRate;
	U32 Alternate;
	U32 Protocol;
	U64 FormatCode; // UAC1/UAC4 format tag or UAC2/UAC3 format bitmap.
	U32 ControlWordBytes;
	U32 AuxiliaryProtocols; // UAC4 wAuxProtocols, including HDCP.
	U32 SlotBytes;          // Stride for AUDIO_CMD_USB_PACKETS.
	U32 IntervalUS;
	U32 MaxPackets;
	U32 FeedbackQ16;        // Samples per millisecond, zero until received.
	U32 StartDelay;
	U32 StartDelayUnits;    // Zero undefined, one milliseconds, two samples.
};

// Native USB_PACKETS mode transfers complete service intervals. Lengths
// supplies write lengths or receives per-interval read results. xHCI supports
// zero-length write intervals.
// Set io_Offset to the last received generation, or zero for the first event.
#define AUDIO_CLOCK_READY 1U
#define AUDIO_CLOCK_LOST 2U
struct AudioClockEvent
{
	U32 Generation;
	U32 State;
	U32 SampleRate;
};

struct AudioUSBPackets
{
	PTR Data;
	U16 *Lengths;
	U32 Count;
	U32 Capacity; // Size of Data in bytes.
};

#define AUDIO_UAC4_BATCH_MAX 16U
#define AUDIO_UAC4_BATCH_MUTE 1U
#define AUDIO_UAC4_BATCH_GAIN 2U
#define AUDIO_UAC4_BATCH_AGC 3U
struct AudioUAC4FeatureChange
{
	U16 Channel; // Zero is the primary channel.
	U16 Control; // AUDIO_UAC4_BATCH_*.
	S32 Value;   // Gain in 1/256 dB, or 0/1 for mute and AGC.
};


#define AUDIO_ENDPOINT_VERSION 1
// Enumeration version 2 includes native-only interfaces. Record size is unchanged.
#define AUDIO_ENDPOINT_NATIVE_VERSION 2
// Add TRY_USB to the native version to skip USB when its audio lock is busy.
// The query device sets USB_BUSY in io_Offset when its USB results were omitted.
#define AUDIO_ENDPOINT_ENUM_TRY_USB ( 1UL << 16 )
#define AUDIO_ENDPOINT_ENUM_USB_BUSY ( 1UL << 17 )
#define AUDIO_UNIT_ENDPOINT 0xfffffffeUL
#define AUDIO_UNIT_FIRST_OUTPUT 0xfffffffdUL
#define AUDIO_ENDPOINT_INPUT 1
#define AUDIO_ENDPOINT_OUTPUT 2
#define AUDIO_TRANSPORT_USB 1
#define AUDIO_TRANSPORT_BLUETOOTH 2
#define AUDIO_TRANSPORT_PCI 3
#define AUDIO_BLUETOOTH_ID "bluetooth"
#define AUDIO_ENDPOINT_BUSY 1
// Available native encodings in version 2 endpoint flags.
#define AUDIO_ENDPOINT_ENCODING_BIT( encoding ) ( 1U << ( 8U + ( encoding ) ) )
#define AUDIO_ENDPOINT_ID_SIZE 64
#define AUDIO_ENDPOINT_NAME_SIZE 64
#define AUDIO_ENDPOINT_MAX_RATES 82
#define AUDIO_MIXER_MAX_OUTPUTS 4U

struct AudioMixerStart
{
	U32 OutputCount; // Zero requests fresh automatic discovery.
	char OutputID[AUDIO_MIXER_MAX_OUTPUTS][AUDIO_ENDPOINT_ID_SIZE];
};
#define AUDIO_ENDPOINT_LEVEL_FULL 100U
#define AUDIO_ENDPOINT_LEVEL_MUTED 0x80U
#define AUDIO_ENDPOINT_LEVEL_CHANGE_VOLUME 1U
#define AUDIO_ENDPOINT_LEVEL_CHANGE_MUTE 2U
#define AUDIO_ENDPOINT_LEVEL_READ_WINDOW 4U

struct AudioEndpointLevel
{
	char ID[AUDIO_ENDPOINT_ID_SIZE];
	U32 Direction;
	U32 Level; // Percentage with AUDIO_ENDPOINT_LEVEL_MUTED.
	U32 Change; // SET update mask, or READ_WINDOW on GET to read recent batches since Peak.
	U32 Peak; // Low 16 bits hold the peak. High 16 bits hold the PCM batch sequence.
};
#define AUDIO_ENCODING_PCM_S16LE 1
#define AUDIO_ENCODING_PCM_S8 2
#define AUDIO_ENCODING_PCM_U8 3
#define AUDIO_ENCODING_PCM_S24LE 4
#define AUDIO_ENCODING_PCM_S24_IN_32LE 5
#define AUDIO_ENCODING_PCM_S32LE 6
#define AUDIO_ENCODING_PCM_FLOAT32LE 7
#define AUDIO_ENCODING_ALAW 8
#define AUDIO_ENCODING_MULAW 9
#define AUDIO_ENCODING_DSD_LE64 10
#define AUDIO_ENCODING_IEC61937_LE16 11
#define AUDIO_ENCODING_USB_PACKETS 12
#define AUDIO_ENDPOINT_INTEGER_PCM ( AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S8 ) | \
	AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_U8 ) | AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S16LE ) | \
	AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S24LE ) | AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S24_IN_32LE ) | \
	AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S32LE ) )
#define AUDIO_PLAYBACK_UNIT_BASE 16
#define AUDIO_MAX_UNITS 32
#define AUDIO_NATIVE_INPUT_BASE 32
#define AUDIO_NATIVE_OUTPUT_BASE 48
#define AUDIO_NATIVE_MAX_UNITS 64
#define AUDIO_UNIT_BLUETOOTH AUDIO_NATIVE_MAX_UNITS
#define AUDIO_UNIT_PCI ( AUDIO_UNIT_BLUETOOTH + 1 )
#define AUDIO_UNIT_ES1370 ( AUDIO_UNIT_PCI + 1 )
#define AUDIO_UNIT_VIRTIO_SOUND ( AUDIO_UNIT_PCI + 2 )
#define AUDIO_PCI_UNIT_COUNT 3U
#define AUDIO_UNIT_PCI_END ( AUDIO_UNIT_PCI + AUDIO_PCI_UNIT_COUNT )
#define AUDIO_ENDPOINT_CAPACITY AUDIO_UNIT_PCI_END
#define AUDIO_ERR_NO_SAMPLES (-40)
#define AUDIO_ERR_RATE_SETUP (-41)
#define AUDIO_ERR_NO_PACKETS (-42)
#define AUDIO_ERR_SHORT_WRITE (-43)
#define AUDIO_ERR_SHORT_READ (-44)
#define AUDIO_ERR_FEEDBACK (-45)
#define AUDIO_ERR_CLOCK_QUERY (-46)
#define AUDIO_ERR_MUTE_CONTROL (-47)
#define AUDIO_ERR_GAIN_QUERY (-48)
#define AUDIO_ERR_AUTOMATIC_GAIN (-49)
#define AUDIO_ERR_BLUETOOTH (-50)
#define AUDIO_ERR_UAC4_COMMIT (-51)
#define AUDIO_ERR_CLOCK_LOST (-52)

struct AudioFormat
{
	U32 Encoding;
	U32 SampleRate;
	U32 Channels;
	U32 BitsPerSample;
	U32 PacketBytes;
	U32 VendorID;
	U32 DeviceID;
};

struct AudioClockSelector
{
	U32 Pins;
	U32 Pin;
	U32 Writable;
};

struct AudioChannelLayout
{
	U32 Channels;
	U32 PositionMask; // USB Audio spatial positions. Zero means no positions declared.
	U32 NamesStringIndex;
};

struct AudioPlaybackInfo
{
	struct AudioFormat Format;
	U32 IntervalUS;
	U32 PacketsPerWrite;
	U32 MaxQueuedWrites;
};

struct AudioMute
{
	U8 Muted;
	U8 Writable;
};

struct AudioGain
{
	S32 Minimum;
	S32 Maximum;
	S32 Current;
	S32 Step;
};

struct AudioGainSubrange
{
	S32 Minimum;
	S32 Maximum;
	S32 Step;
};

// Values use 1/256 dB. Current can be AUDIO_GAIN_SILENCE.
// A single-value subrange has equal endpoints and a zero Step.
struct AudioGainRanges
{
	S32 Current;
	U32 Count;
	struct AudioGainSubrange Ranges[AUDIO_GAIN_MAX_RANGES];
};

struct AudioEndpoint
{
	U32 Direction;
	U32 Transport;
	U32 Flags;
	U32 LegacyUnit;
	struct AudioFormat DefaultFormat;
	U32 RateCount;
	U32 MinimumRate; // Continuous range when RateCount is zero.
	U32 MaximumRate;
	U32 Rates[AUDIO_ENDPOINT_MAX_RATES];
	char ID[AUDIO_ENDPOINT_ID_SIZE];
	char Name[AUDIO_ENDPOINT_NAME_SIZE];
};

// Open AUDIO_UNIT_ENDPOINT with this request, matching ID and Direction.
struct AudioEndpointRequest
{
	struct IOStdReq IO;
	U32 Version;
	U32 Direction;
	char ID[AUDIO_ENDPOINT_ID_SIZE];
};

#endif
