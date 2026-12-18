
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <devices/usb2audio.h>
#include <devices/usb2pcm.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "Micromod/micromod.h"

// --

#define MOD_HEADER_BYTES 1084
#define MOD_MAX_FRAMES 4096
#define MOD_DEFAULT_FRAMES 1024
#define MOD_GAIN_ONE 65536
#define MOD_OUTPUT_SLOTS 2

struct ModOutput
{
	struct IOStdReq *Request;
	U8 PCM[ MOD_MAX_FRAMES * 4 ];
	BOOL Pending;
};

struct ModStream
{
	struct AudioPlaybackInfo Playback;
	struct AudioFormat Format;
	struct ModOutput Output[MOD_OUTPUT_SLOTS];
	S16 Stereo[ MOD_MAX_FRAMES * 2 ];
	U64 BatchSamples;
	U32 Phase;
	U32 Depth;
	S32 Gain;
	U16 Command;
};

// --

static BOOL
ReadExact( BPTR file, PTR data, S32 length )
{
	return ( Read( file, data, length ) == length );
}

// --

static S8 *
LoadModule( const char *path )
{
	S8 header[ MOD_HEADER_BYTES ];
	S8 *module;
	BPTR file;
	S32 length;

	module = NULL;

	file = Open( path, MODE_OLDFILE );

	if ( ! file )
	{
		Printf( "Could not open %s.\n", path );

		return ( NULL );
	}

	if ( ( ! ReadExact( file, header, sizeof( header ) ) ) ||
		( ! header[950] ) || ( (U8) header[950] > 128 ) ||
		( ( memcmp( header + 1080, "M.K.", 4 ) ) && ( memcmp( header + 1080, "M!K!", 4 ) ) &&
		  ( memcmp( header + 1080, "FLT4", 4 ) ) && ( memcmp( header + 1080, "N.T.", 4 ) ) &&
		  ( memcmp( header + 1080, "4CHN", 4 ) ) ) )
	{
		Printf( "Expected a four-channel ProTracker MOD.\n" );

		goto close_file;
	}

	length = micromod_calculate_mod_file_len( header );

	if ( ( length < MOD_HEADER_BYTES ) || ( GetFileSize( file ) < length ) )
	{
		Printf( "The MOD is incomplete.\n" );

		goto close_file;
	}

	module = AllocVecTags( length, TAG_END );

	if ( ! module )
	{
		Printf( "Could not allocate the MOD buffer.\n" );

		goto close_file;
	}

	memcpy( module, header, sizeof( header ) );

	if ( ! ReadExact( file, module + sizeof( header ), length - sizeof( header ) ) )
	{
		Printf( "Could not read the MOD.\n" );

		FreeVec( module );

		module = NULL;
	}

close_file:
	Close( file );

	return ( module );
}

// --

static BOOL
QueryOutput( struct ModStream *stream )
{
	struct AudioPlaybackInfo *info;
	struct IOStdReq *ioreq;

	U64 batchUS;
	U64 batchSamples;

	info = &stream->Playback;
	ioreq = stream->Output[0].Request;
	stream->BatchSamples = (U64) MOD_DEFAULT_FRAMES * 1000000U;
	stream->Phase = 0;
	stream->Depth = 1;
	stream->Command = CMD_WRITE;
	ioreq->io_Command = AUDIO_CMD_GET_PLAYBACK_INFO;
	ioreq->io_Data = info;
	ioreq->io_Length = sizeof( *info );

	if ( ( ! DoIO( (PTR) ioreq ) ) && ( ioreq->io_Actual == sizeof( *info ) ) )
	{
		stream->Format = info->Format;

		if ( info->MaxQueuedWrites >= 2 )
		{
			batchUS = (U64) info->IntervalUS * info->PacketsPerWrite;
			batchSamples = MIN( batchUS, 1000000U ) * info->Format.SampleRate;
			stream->Depth = MIN( info->MaxQueuedWrites, MOD_OUTPUT_SLOTS );
			stream->Command = AUDIO_CMD_QUEUE_WRITE;

			if ( batchSamples >= 1000000U )
			{
				stream->BatchSamples = MIN( batchSamples, (U64) MOD_MAX_FRAMES * 1000000U );
			}
		}
	}
	else
	{
		ioreq->io_Command = AUDIO_CMD_QUERY;
		ioreq->io_Data = &stream->Format;
		ioreq->io_Length = sizeof( stream->Format );
		ioreq->io_Offset = 0;

		if ( ( DoIO( (PTR) ioreq ) ) || ( ioreq->io_Actual != sizeof( stream->Format ) ) )
		{
			return ( FALSE );
		}
	}

	return ( ( stream->Format.Encoding == AUDIO_ENCODING_PCM_S16LE ) &&
		( stream->Format.BitsPerSample == 16 ) &&
		( stream->Format.Channels >= 1 ) && ( stream->Format.Channels <= 2 ) &&
		( stream->Format.SampleRate >= 8000 ) && ( stream->Format.SampleRate <= 384000 ) );
}

// --

static U32
FillOutput( struct ModStream *stream, struct ModOutput *output )
{
	U64 samples;
	U32 channels;
	U32 frames;
	U32 frame;
	S32 left;
	S32 right;
	U8 *pcm;

	channels = stream->Format.Channels;
	pcm = output->PCM;
	samples = stream->BatchSamples + stream->Phase;
	frames = samples / 1000000U;
	stream->Phase = samples % 1000000U;

	memset( stream->Stereo, 0, frames * 2 * sizeof( S16 ) );

	frames = micromod_get_audio_once( stream->Stereo, frames );

	for( frame = 0; frame < frames; frame++ )
	{
		left = stream->Stereo[frame * 2];
		right = stream->Stereo[frame * 2 + 1];

		if ( channels == 1 )
		{
			left = ( left + right ) / 2;
		}

		AudioPCM_Encode( pcm, AUDIO_ENCODING_PCM_S16LE, 2, left * stream->Gain );

		if ( channels == 2 )
		{
			AudioPCM_Encode( pcm + 2, AUDIO_ENCODING_PCM_S16LE, 2, right * stream->Gain );
		}

		pcm += channels * 2;
	}

	return ( frames * channels * 2 );
}

// --

static BOOL
PrepareOutput( struct ModStream *stream, struct ModOutput *output )
{
	struct IOStdReq *ioreq;

	U32 bytes;

	bytes = FillOutput( stream, output );

	if ( ! bytes )
	{
		return ( FALSE );
	}

	ioreq = output->Request;
	ioreq->io_Command = stream->Command;
	ioreq->io_Data = output->PCM;
	ioreq->io_Length = bytes;
	ioreq->io_Offset = 0;

	return ( TRUE );
}

// --

static S32
PlayModule( struct ModStream *stream, struct MsgPort *port )
{
	struct ModOutput *output;
	struct IOStdReq *ioreq;

	U32 mask;
	U32 signals;
	U32 index;
	U32 next;
	U32 pending;
	U32 prepared;
	U32 gapUS;
	S32 result;
	BOOL finished;

	mask = ( 1UL << port->mp_SigBit ) | SIGBREAKF_CTRL_C;
	signals = 0;
	pending = 0;
	gapUS = 0;
	result = RETURN_OK;
	finished = FALSE;

	// Render the startup queue before the first write starts the USB schedule.
	for ( prepared = 0; prepared < stream->Depth; prepared++ )
	{
		if ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C )
		{
			return ( RETURN_WARN );
		}

		if ( ! PrepareOutput( stream, &stream->Output[prepared] ) )
		{
			finished = TRUE;
			break;
		}
	}

	for ( index = 0; index < prepared; index++ )
	{
		if ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C )
		{
			result = RETURN_WARN;
			finished = TRUE;
			break;
		}

		output = &stream->Output[index];
		output->Pending = TRUE;
		pending++;

		SendIO( (PTR) output->Request );
	}

	next = pending % stream->Depth;

	while( ( ! finished ) || ( pending ) )
	{
		if ( ( signals | SetSignal( 0, 0 ) ) & SIGBREAKF_CTRL_C )
		{
			result = RETURN_WARN;

			break;
		}

		index = ( next + stream->Depth - pending ) % stream->Depth;
		output = &stream->Output[index];
		ioreq = output->Request;

		if ( ( pending ) && ( CheckIO( (PTR) ioreq ) ) )
		{
			WaitIO( (PTR) ioreq );

			output->Pending = FALSE;
			pending--;

			if ( stream->Command == AUDIO_CMD_QUEUE_WRITE )
			{
				gapUS += MIN( ioreq->io_Offset, ~0U - gapUS );
			}

			if ( ( ioreq->io_Error ) || ( ioreq->io_Actual != ioreq->io_Length ) )
			{
				Printf( "MOD playback failed (error %ld).\n", (S32) ioreq->io_Error );

				result = RETURN_FAIL;

				break;
			}
		}
		else if ( ( ! finished ) && ( pending < stream->Depth ) )
		{
			output = &stream->Output[next];
			ioreq = output->Request;

			if ( PrepareOutput( stream, output ) )
			{
				output->Pending = TRUE;
				pending++;
				next = ( next + 1 ) % stream->Depth;

				SendIO( (PTR) ioreq );
			}
			else
			{
				finished = TRUE;
			}
		}
		else
		{
			signals = Wait( mask );
		}
	}

	for( index = 0; index < stream->Depth; index++ )
	{
		output = &stream->Output[index];

		if ( output->Pending )
		{
			ioreq = output->Request;

			if ( ! CheckIO( (PTR) ioreq ) )
			{
				AbortIO( (PTR) ioreq );
			}

			WaitIO( (PTR) ioreq );
		}
	}

	if ( gapUS )
	{
		Printf( "USB output reported %lu us of playback gaps.\n", gapUS );
	}

	return ( result );
}

// --

int
main( int argc, char **argv )
{
	struct ModStream *stream;
	struct MsgPort *port;
	struct IOStdReq *ioreq;

	S8 *module;
	char *end;
	long gainDB;
	S32 result;
	U32 slots;

	if ( ( argc < 2 ) || ( argc > 3 ) )
	{
		Printf( "Usage: USB2Mod <four-channel MOD file> [gain in dB, -96 to 0]\n" );

		return ( RETURN_ERROR );
	}

	gainDB = 0;

	if ( argc == 3 )
	{
		gainDB = strtol( argv[2], &end, 10 );

		if ( ( end == argv[2] ) || ( *end ) || ( gainDB < -96 ) || ( gainDB > 0 ) )
		{
			Printf( "Choose an integer gain from -96 to 0 dB.\n" );

			return ( RETURN_ERROR );
		}
	}

	module = LoadModule( argv[1] );

	if ( ! module )
	{
		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	// The audio worker reads the PCM and writes the format replies.
	stream = AllocVecTags( sizeof( *stream ), AVT_Type, MEMF_SHARED, TAG_END );

	if ( ! stream )
	{
		goto free_module;
	}

	stream->Gain = (S32) ( MOD_GAIN_ONE * pow( 10.0, gainDB / 20.0 ) + 0.5 );

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto free_stream;
	}

	ioreq = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *ioreq ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! ioreq )
	{
		goto free_port;
	}

	if ( OpenDevice( AUDIO_DEVICE_NAME, AUDIO_UNIT_FIRST_OUTPUT, (PTR) ioreq, 0 ) )
	{
		Printf( "Could not open a usb2audio.device output.\n" );

		goto free_request;
	}

	stream->Output[0].Request = ioreq;
	stream->Output[0].Pending = FALSE;
	slots = 1;

	if ( ! QueryOutput( stream ) )
	{
		Printf( "The output did not report a supported 16-bit PCM format.\n" );

		goto close_audio;
	}

	if ( micromod_initialise( module, stream->Format.SampleRate ) )
	{
		Printf( "Could not initialise the ProTracker module.\n" );

		goto close_audio;
	}

	for ( ; slots < stream->Depth; slots++ )
	{
		stream->Output[slots].Request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Duplicate, ioreq, TAG_END );

		if ( ! stream->Output[slots].Request )
		{
			goto close_audio;
		}

		stream->Output[slots].Pending = FALSE;
	}

	Printf( "Playing %s. Press Ctrl-C to stop.\n", argv[1] );

	result = PlayModule( stream, port );

close_audio:
	while ( slots > 1 )
	{
		FreeSysObject( ASOT_IOREQUEST, stream->Output[--slots].Request );
	}

	CloseDevice( (PTR) ioreq );

free_request:
	FreeSysObject( ASOT_IOREQUEST, ioreq );

free_port:
	FreeSysObject( ASOT_PORT, port );

free_stream:
	FreeVec( stream );

free_module:
	FreeVec( module );

	return ( result );
}

// --
