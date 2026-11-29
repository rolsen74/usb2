
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <exec/io.h>
#include <exec/devices.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include "Playback.h"

// --

static U32
IntervalFrames( U32 rate, U32 interval )
{
	U32 product;
	U32 divisor;
	U32 remainder;

	// Use complete service intervals, including fractional frame cycles at 44.1 kHz.
	product = rate * interval;
	divisor = 1000000U;
	remainder = product % divisor;

	while( remainder )
	{
		product = divisor;
		divisor = remainder;
		remainder = product % divisor;
	}

	return ( rate * interval / divisor );
}

// --

S32
SDR_OpenPlayback( struct SDRPlayback *play, U32 output, U32 sampleRate )
{
	struct IOStdReq *request;
	struct AudioPlaybackInfo info;

	U32 unit;
	U32 last;
	U32 frames;
	U32 multiplexRate;
	U32 slot;
	U32 interval;
	U32 frameBytes;
	S32 error;

	play->Port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! play->Port )
	{
		goto allocation_failed;
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ),
		ASOIOR_ReplyPort, play->Port, TAG_END );

	if ( ! request )
	{
		goto allocation_failed;
	}

	play->Slots[0].Request = request;
	unit = ( output == SDR_OUTPUT_AUTO ) ? AUDIO_PLAYBACK_UNIT_BASE : output;
	last = ( output == SDR_OUTPUT_AUTO ) ? AUDIO_NATIVE_MAX_UNITS - 1 : output;

	for( ; unit <= last; unit++ )
	{
		if ( ( unit >= AUDIO_MAX_UNITS ) && ( unit < AUDIO_NATIVE_OUTPUT_BASE ) )
		{
			unit = AUDIO_NATIVE_OUTPUT_BASE;
		}

		error = OpenDevice( AUDIO_DEVICE_NAME, unit, (PTR) request,
			( unit >= AUDIO_NATIVE_OUTPUT_BASE ) ? AUDIO_OPEN_NATIVE_PCM : 0 );

		if ( error )
		{
			continue;
		}

		request->io_Command = AUDIO_CMD_QUERY;
		request->io_Data = & play->Format;
		request->io_Length = sizeof( play->Format );

		error = DoIO( (PTR) request );

		play->SampleBytes = AudioPCM_SampleBytes( play->Format.Encoding );

		if ( ( ! error ) && ( request->io_Actual == sizeof( play->Format ) ) &&
			( play->SampleBytes ) &&
			( play->Format.BitsPerSample == AudioPCM_ValidBits( play->Format.Encoding ) ) &&
			( play->Format.Channels >= 1 ) && ( play->Format.Channels <= 2 ) &&
			( play->Format.SampleRate ) && ( play->Format.SampleRate <= 192000U ) )
		{
			play->Opened = TRUE;
			play->Unit = unit;

			break;
		}

		CloseDevice( (PTR) request );
	}

	if ( ! play->Opened )
	{
		Printf( "No compatible USB audio playback unit found in %lu-%lu.\n",
			( output == SDR_OUTPUT_AUTO ) ? (U32) AUDIO_PLAYBACK_UNIT_BASE : output, last );

		return ( FALSE );
	}

	multiplexRate = sampleRate / SDR_FM_DECIMATION;
	frames = ( ( SDR_FM_BLOCK_PAIRS / SDR_FM_DECIMATION ) * play->Format.SampleRate +
		multiplexRate - 1 ) / multiplexRate;
	play->BlockFrames = frames;

	play->Depth = Audio_QueuedWriteDepth( &request->io_Device->dd_Library );

	interval = 1000;
	request->io_Command = AUDIO_CMD_GET_PLAYBACK_INFO;
	request->io_Data = &info;
	request->io_Length = sizeof( info );

	error = DoIO( (PTR) request );

	if ( ( ! error ) && ( request->io_Actual == sizeof( info ) ) && ( info.IntervalUS ) && ( info.IntervalUS <= 16000U ) )
	{
		interval = info.IntervalUS;
	}

	frameBytes = AudioPCM_FrameBytes( &play->Format );

	play->QuantumBytes = IntervalFrames( play->Format.SampleRate, interval ) * frameBytes;
	play->BufferBytes = frames * frameBytes * SDR_PLAYBACK_BLOCKS + play->QuantumBytes;

	play->Staging = AllocVecTags( play->BufferBytes, TAG_END );

	if ( ! play->Staging )
	{
		goto allocation_failed;
	}

	for( slot = 0; slot <= play->Depth; slot++ )
	{
		if ( slot )
		{
			play->Slots[slot].Request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ),
				ASOIOR_ReplyPort, play->Port, TAG_END );

			if ( ! play->Slots[slot].Request )
			{
				goto allocation_failed;
			}

			play->Slots[slot].Request->io_Device = request->io_Device;
			play->Slots[slot].Request->io_Unit = request->io_Unit;
		}

		play->Slots[slot].Buffer = AllocVecTags( play->BufferBytes, TAG_END );

		if ( ! play->Slots[slot].Buffer )
		{
			goto allocation_failed;
		}
	}

	return ( TRUE );

allocation_failed:
	Printf( "Could not allocate the USB audio playback resources.\n" );

	return ( FALSE );
}

// --
