
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include <dos/dostags.h>
#include <exec/exectags.h>
#include "USB2AHI.h"

// --

static BOOL
ReadFormat( struct IOStdReq *io, struct AudioFormat *format )
{
	io->io_Command = AUDIO_CMD_QUERY;
	io->io_Data = format;
	io->io_Length = sizeof( *format );

	return ( ( ! DoIO( (APTR) io ) ) && ( io->io_Actual == sizeof( *format ) ) &&
		( AHI_CompatibleFormat( format ) ) );
}

// --

static BOOL
Deliver( struct AHIRecording *record, struct AHIRecordMessage *message )
{
	struct AHIAudioCtrlDrv *audio;

	BOOL published;

	audio = record->Audio;
	published = FALSE;

	Forbid();

	if ( audio->ahiac_SamplerFunc )
	{
		record->Utility->CallHookPkt( audio->ahiac_SamplerFunc, audio, message );

		published = TRUE;
	}

	Permit();

	return ( published );
}

// --

static U32
Convert( const U8 *raw, S16 *samples, ULONG frames, const struct AudioFormat *format, LONG gain )
{
	ULONG index;
	ULONG bytes;
	S32 left;
	S32 right;
	U32 peak;
	U32 magnitude;

	bytes = AudioPCM_SampleBytes( format->Encoding );
	peak = 0;

	for( index = 0; index < frames; index++ )
	{
		left = AudioPCM_Decode( raw, format->Encoding, bytes );

		right = left;
		raw += bytes;

		if ( format->Channels == 2 )
		{
			right = AudioPCM_Decode( raw, format->Encoding, bytes );

			raw += bytes;
		}

		left = (S16) ( ( (S64) left * gain ) / 4294967296LL );
		right = (S16) ( ( (S64) right * gain ) / 4294967296LL );
		*samples++ = left;
		*samples++ = right;
		magnitude = MAX( (U32) ( left < 0 ? -left : left ), (U32) ( right < 0 ? -right : right ) );
		peak = MAX( peak, magnitude );
	}

	return ( peak );
}

// --

static ULONG
RecordUSB( struct AHIRecording *record, struct IOStdReq *io, struct TimeRequest *timer )
{
	struct AudioFormat format;
	struct AHIRecordMessage message;

	U8 *raw;
	S16 *samples;
	ULONG slot;
	ULONG rate;
	ULONG bytes;
	ULONG length;
	ULONG frames;
	ULONG frameBytes;
	ULONG missing;
	ULONG silence;
	ULONG delivered;
	ULONG index;
	U32 percent;
	U32 peak;
	LONG gain;
	ULONG result;
	ULONG empty;
	ULONG shortReads;
	U64 recorded;
	BOOL started;

	rate = record->Audio->ahiac_MixFreq;

	if ( ! ReadFormat( io, & format ) )
	{
		return ( AHIE_UNKNOWN );
	}

	if ( ( format.SampleRate != rate ) &&
		( ( ! AHI_SetUSBRate( io, rate ) ) || ( ! ReadFormat( io, & format ) ) || ( format.SampleRate != rate ) ) )
	{
		return ( AHIE_BADSAMPLETYPE );
	}

	frameBytes = AudioPCM_FrameBytes( & format );
	frames = MAX( 1U, MIN( USB2_AHI_RECORD_FRAMES, rate / 25 ) );
	bytes = frameBytes * frames;
	started = FALSE;
	empty = 0;
	shortReads = 0;
	recorded = 0;
	result = AHIE_NOMEM;
	message.ahirm_Type = AHIST_S16S;

	raw = AllocVecTags( bytes, TAG_END );

	if ( ! raw )
	{
		goto finished;
	}

	result = AHIE_ABORTED;

	while( ! ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) )
	{
		io->io_Command = AUDIO_CMD_READ_TIMED;
		io->io_Data = raw;
		io->io_Length = bytes;
		io->io_Offset = 0;

		SendIO( (APTR) io );

		result = AHI_WaitIO( io, timer, TRUE );

		if ( result == AHIE_ABORTED )
		{
			AHI_DrainIO( io );

			break;
		}

		if ( ( result != AHIE_OK ) || ( ( io->io_Error ) && ( io->io_Error != AUDIO_ERR_SHORT_READ ) ) ||
			( io->io_Actual > bytes ) || ( io->io_Actual % frameBytes ) )
		{
			DebugPrintF( "USB2 AHI: recording stopped, wait %lu, USB error %ld, %lu bytes.\n",
				result, (LONG) io->io_Error, io->io_Actual );

			result = AHIE_UNKNOWN;

			break;
		}

		length = io->io_Actual / frameBytes;
		missing = ( (U64) io->io_Offset * rate + 500000U ) / 1000000U;
		empty = length ? 0 : empty + 1;
		shortReads += io->io_Error == AUDIO_ERR_SHORT_READ;

		if ( empty >= 3 )
		{
			DebugPrintF( "USB2 AHI: recording stopped after repeated reads without PCM.\n" );

			result = AHIE_UNKNOWN;

			break;
		}

		if ( ( ! started ) && ( ! length ) )
		{
			continue;
		}

		// Publish PCM and its trailing gap together for consumers that latch one pointer.
		silence = MIN( missing, USB2_AHI_RECORD_CALLBACK_FRAMES - length );
		delivered = length + silence;

		if ( ! delivered )
		{
			continue;
		}

		slot = record->NextBuffer;

		if ( delivered > record->Capacity[slot] )
		{
			samples = AllocVecTags( MAX( frames, delivered ) * 2 * sizeof( *samples ), TAG_END );

			if ( ! samples )
			{
				result = AHIE_NOMEM;
				break;
			}

			FreeVec( record->Buffers[slot] );

			record->Buffers[slot] = samples;
			record->Capacity[slot] = MAX( frames, delivered );
		}

		if ( ! started )
		{

			started = TRUE;
			record->StartError = AHIE_OK;

			Signal( record->Parent, record->StartMask );
		}

		samples = record->Buffers[slot];
		recorded += length;

		gain = __atomic_load_n( &record->Gain, __ATOMIC_RELAXED );
		percent = USB2_AHI_PLAYBACK_VOLUME_FULL;

		if ( ( record->Stack ) &&
			( record->Stack->USB2_Attr_Get( 1, USB2Tag_Attr_AHIUnitLevel,
				&percent, sizeof( percent ) ) == sizeof( percent ) ) &&
			( percent <= USB2_AHI_PLAYBACK_VOLUME_FULL ) )
		{
			gain = gain * percent / USB2_AHI_PLAYBACK_VOLUME_FULL;
		}

		if ( ( record->Stack ) && ( record->GainUnit > 1 ) && ( record->GainUnit < USB2_AHI_UNIT_COUNT ) &&
			( record->Stack->USB2_Attr_Get( record->GainUnit, USB2Tag_Attr_AHIUnitLevel,
				&percent, sizeof( percent ) ) == sizeof( percent ) ) &&
			( percent <= USB2_AHI_PLAYBACK_VOLUME_FULL ) )
		{
			gain = gain * percent / USB2_AHI_PLAYBACK_VOLUME_FULL;
		}

		peak = Convert( raw, samples, length, &format, gain );

		if ( ( record->Stack ) && ( record->GainUnit >= 2 ) && ( record->GainUnit < USB2_AHI_UNIT_COUNT ) )
		{
			record->Stack->USB2_Attr_Set( USB2_AHI_UNIT_COUNT + record->GainUnit,
				USB2Tag_Attr_AHIUnitPeak, &peak, sizeof( peak ) );
		}

		for( index = length * 2; index < delivered * 2; index++ )
		{
			samples[index] = 0;
		}

		message.ahirm_Buffer = samples;
		message.ahirm_Length = delivered;
		if ( Deliver( record, & message ) )
		{
			record->NextBuffer = slot ^ 1;
		}
	}

	io->io_Command = CMD_RESET;
	io->io_Data = NULL;
	io->io_Length = 0;

	SendIO( (APTR) io );

	AHI_WaitIO( io, timer, FALSE );

	DebugPrintF( "USB2 AHI: recorded %lu frames, %lu short USB reads.\n", (ULONG) MIN( recorded, ~0UL ), shortReads );

finished:
	FreeVec( raw );

	return ( started ? AHIE_OK : result );
}

// --

static int32
RecordEntry( void )
{
	struct AHIRecording *record;
	struct AudioEndpointRequest *request;
	struct TimeRequest *timer;
	struct MsgPort *port;
	struct Task *task;

	ULONG unit;
	ULONG result;

	task = FindTask( NULL );

	record = task->tc_UserData;
	request = NULL;
	timer = NULL;
	result = AHIE_NOMEM;

	ObtainSemaphore( & record->Lifetime );

	__atomic_store_n( & record->Worker, task, __ATOMIC_RELAXED );

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto finished;
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ),
		ASOIOR_ReplyPort, port, TAG_END );

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ),
		ASOIOR_ReplyPort, port, TAG_END );

	if ( ( ! request ) || ( ! timer ) )
	{
		goto finished;
	}

	result = AHIE_UNKNOWN;

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, & timer->Request, 0 ) )
	{
		goto finished;
	}

	unit = record->Endpoint->LegacyUnit;

	if ( record->Endpoint->ID[0] )
	{
		request->Version = AUDIO_ENDPOINT_VERSION;
		request->Direction = AUDIO_ENDPOINT_INPUT;
		unit = AUDIO_UNIT_ENDPOINT;

		CopyMem( (APTR) record->Endpoint->ID, request->ID, sizeof( request->ID ) );
	}

	if ( ! OpenDevice( AUDIO_DEVICE_NAME, unit, (APTR) request, AUDIO_OPEN_NO_RECONNECT | AUDIO_OPEN_NATIVE_PCM ) )
	{
		result = RecordUSB( record, & request->IO, timer );

		CloseDevice( (APTR) request );
	}
	else
	{
		DebugPrintF( "USB2 AHI: could not open USB capture (error %ld).\n", (LONG) request->IO.io_Error );
	}

	CloseDevice( & timer->Request );

finished:
	if ( timer )
	{
		FreeSysObject( ASOT_IOREQUEST, timer );
	}

	if ( request )
	{
		FreeSysObject( ASOT_IOREQUEST, request );
	}

	if ( port )
	{
		FreeSysObject( ASOT_PORT, port );
	}

	Forbid();

	__atomic_store_n( & record->Worker, NULL, __ATOMIC_RELAXED );

	if ( result != AHIE_OK )
	{
		record->StartError = result;

		Signal( record->Parent, record->StartMask );
	}

	ReleaseSemaphore( & record->Lifetime );

	return ( 0 );
}

// --

ULONG
AHI_RecordStart( struct AHIRecording *record, struct DOSIFace *dos, const struct AudioEndpoint *endpoint, U32 gainUnit )
{
	struct Process *worker;

	LONG signal;
	ULONG result;

	if ( ( ! endpoint ) || ( ! record->Audio->ahiac_SamplerFunc ) )
	{
		return ( AHIE_HALFDUPLEX );
	}

	AHI_RecordStop( record );

	signal = AllocSignal( -1 );

	if ( signal < 0 )
	{
		return ( AHIE_NOMEM );
	}

	record->Parent = FindTask( NULL );

	record->Endpoint = endpoint;
	record->GainUnit = gainUnit;
	record->StartMask = 1UL << signal;
	record->StartError = AHIE_NOMEM;

	worker = dos->CreateNewProcTags( NP_Entry, RecordEntry, NP_Name, "USB2 AHI recording",
		NP_Priority, AUDIO_WORKER_PRIORITY, NP_UserData, record, TAG_END );

	if ( worker )
	{
		Wait( record->StartMask );
	}

	result = record->StartError;

	FreeSignal( signal );

	return ( result );
}

// --

void
AHI_RecordStop( struct AHIRecording *record )
{
	Forbid();

	if ( record->Worker )
	{
		Signal( record->Worker, SIGBREAKF_CTRL_C );
	}

	Permit();

	ObtainSemaphore( & record->Lifetime );

	ReleaseSemaphore( & record->Lifetime );
}

// --
