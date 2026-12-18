/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_AHI_H
#define USB2_AHI_H

#include <interfaces/dos.h>
#include <interfaces/ahi_sub.h>
#include <interfaces/utility.h>
#include <interfaces/usb2.h>
#include <devices/timer.h>
#include "../Common/AudioDevice.h"

#ifdef USB2_QUIET
#define AHI_TRACE( ... ) do { if ( 0 ) DebugPrintF( __VA_ARGS__ ); } while ( 0 )
#else
#define AHI_TRACE( ... ) DebugPrintF( __VA_ARGS__ )
#endif

#define USB2_AHI_DEFAULT_RATE 48000U
#define USB2_AHI_RECORD_FRAMES 2048U
#define USB2_AHI_RECORD_CALLBACK_FRAMES 16384U
#define USB2_AHI_GAIN_UNITY 0x10000L
#define USB2_AHI_FILTER_TAPS 63
#define USB2_AHI_MAX_BATCH_US 32000U

enum AHIOutputSelection
{
	AHI_OUTPUT_INVALID,
	AHI_OUTPUT_AUTO,
	AHI_OUTPUT_FIRST,
	AHI_OUTPUT_NAMED
};

struct AHIRates
{
	ULONG Count;
	ULONG Values[AUDIO_ENDPOINT_MAX_RATES + 1];
};

struct AHIPlaybackFilter
{
	S32 History[2][USB2_AHI_FILTER_TAPS * 2];
	LONG Coefficients[( USB2_AHI_FILTER_TAPS + 1 ) / 2];
	ULONG Position;
	BOOL Enabled;
};

struct AHIRecording
{
	struct SignalSemaphore Lifetime;
	struct Task *Worker;
	struct Task *Parent;
	struct AHIAudioCtrlDrv *Audio;
	struct UtilityIFace *Utility;
	const struct AudioEndpoint *Endpoint;
	S16 *Buffers[2];
	ULONG Capacity[2];
	ULONG NextBuffer;
	ULONG StartMask;
	ULONG StartError;
	LONG Gain;
	struct USB2IFace *Stack;
	U32 GainUnit;
};

extern struct ExecIFace *IExec;

struct AudioEndpoint *AHI_EnumerateEndpoints( ULONG *count );
enum AHIOutputSelection AHI_OutputPreference( struct DOSIFace *dos, char *id );
const struct AudioEndpoint *AHI_SelectOutput( const struct AudioEndpoint *entries, ULONG count,
	enum AHIOutputSelection selection, const char *id, ULONG bits );
BOOL AHI_CompatibleFormat( const struct AudioFormat *format );
BOOL AHI_SameID( const char *left, const char *right );
BOOL AHI_EndpointSupportsRate( const struct AudioEndpoint *endpoint, ULONG rate );
void AHI_GetRates( struct AHIRates *rates, const struct AudioEndpoint *endpoint, ULONG rate );
void AHI_GetInputRates( struct AHIRates *rates, const struct AudioEndpoint *entries, ULONG count );
BOOL AHI_SetUSBRate( struct IOStdReq *io, ULONG sampleRate );
BOOL AHI_SetUSBEncoding( struct IOStdReq *io, U32 encoding, U32 rate );
void AHI_DrainIO( struct IOStdReq *io );
ULONG AHI_WaitIO( struct IOStdReq *io, struct TimeRequest *timer, BOOL interruptible );
void AHI_InitPlaybackFilter( struct AHIPlaybackFilter *filter, ULONG mixRate, ULONG outputRate );
void AHI_FilterFrame( struct AHIPlaybackFilter *filter, LONG *samples, ULONG channels );
ULONG AHI_RecordStart( struct AHIRecording *record, struct DOSIFace *dos, const struct AudioEndpoint *endpoint, U32 gainUnit );
void AHI_RecordStop( struct AHIRecording *record );

#endif
