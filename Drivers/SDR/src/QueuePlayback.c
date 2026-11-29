
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <exec/io.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>
#include "Playback.h"

// --

S32
SDR_AccountPlayback( struct SDRPlayback *play, const struct IOStdReq *request, S32 error )
{
	play->GapUS += request->io_Offset;

	if ( ( error == AUDIO_ERR_SHORT_WRITE ) && ( request->io_Actual ) &&
		( request->io_Actual < request->io_Length ) )
	{
		play->ShortBytes += request->io_Length - request->io_Actual;
	}
	else if ( ( error ) || ( request->io_Actual != request->io_Length ) )
	{
		Printf( "FM playback failed (error %ld, %lu of %lu bytes).\n",
			error, request->io_Actual, request->io_Length );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

S32
SDR_ServicePlayback( struct SDRPlayback *play )
{
	struct IOStdReq *request;

	U32 slot;
	U32 batch;
	U32 bytes;
	S32 error;

	while( play->Pending )
	{
		request = play->Slots[play->Head].Request;

		if ( ! CheckIO( (PTR) request ) )
		{
			break;
		}

		error = WaitIO( (PTR) request );

		play->Head = ( play->Head + 1 ) % ( play->Depth + 1 );
		play->Pending--;
		play->DroppedSinceReply = 0;

		if ( ! SDR_AccountPlayback( play, request, error ) )
		{
			return ( FALSE );
		}
	}

	batch = ( play->Depth > 1 ) ? 1 : SDR_PLAYBACK_BLOCKS;
	bytes = play->StagedBytes - play->StagedBytes % play->QuantumBytes;

	if ( ( bytes ) && ( play->Pending < play->Depth ) && ( play->StagedBlocks >= batch ) )
	{
		slot = ( play->Head + play->Pending ) % ( play->Depth + 1 );
		request = play->Slots[slot].Request;
		request->io_Command = ( play->Depth > 1 ) ? AUDIO_CMD_QUEUE_WRITE : CMD_WRITE;
		request->io_Data = play->Slots[slot].Buffer;
		request->io_Length = bytes;
		request->io_Offset = 0;
		request->io_Flags = 0;
		play->StagedBytes -= bytes;
		play->StagedBlocks = 0;
		play->Pending++;

		CopyMem( play->Staging, request->io_Data, bytes );

		memmove( play->Staging, play->Staging + bytes, play->StagedBytes );

		SendIO( (PTR) request );
	}

	return ( TRUE );
}

// --

S32
SDR_QueuePlayback( struct SDRPlayback *play, const U8 *pcm, U32 frames )
{
	U8 *dest;
	U32 bytes;
	U32 frame;
	U32 channel;
	S32 sample;

	if ( ! frames )
	{
		return ( TRUE );
	}

	bytes = frames * play->Format.Channels * play->SampleBytes;

	if ( bytes > play->BufferBytes - play->StagedBytes )
	{
		play->SkippedBlocks++;
		play->DroppedSinceReply++;

		if ( play->DroppedSinceReply >= 32 )
		{
			Printf( "USB audio playback stalled.\n" );

			return ( FALSE );
		}

		return ( TRUE );
	}

	dest = play->Staging + play->StagedBytes;

	for( frame = 0; frame < frames; frame++, pcm += 2 )
	{
		sample = AudioPCM_Decode( pcm, AUDIO_ENCODING_PCM_S16LE, 2 );

		sample = (S64) sample * play->Gain / SDR_PLAYBACK_UNITY;

		for( channel = 0; channel < play->Format.Channels; channel++ )
		{
			AudioPCM_Encode( dest, play->Format.Encoding, play->SampleBytes, sample );
			dest += play->SampleBytes;
		}
	}

	play->StagedBytes += bytes;
	play->StagedBlocks++;

	return ( SDR_ServicePlayback( play ) );
}

// --
