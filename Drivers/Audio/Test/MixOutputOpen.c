
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <ctype.h>
#include <string.h>
#include <devices/usb2pcm.h>
#include "MixTest.h"

// --

BOOL
Mix_USBSerialID( const char *id )
{
	const char *suffix;
	U32 index;

	suffix = strrchr( id, '-' );

	if ( ( ! suffix ) || ( suffix[1] != 's' ) || ( strlen( suffix ) != 18 ) || ( strncmp( id, "usb-", 4 ) ) )
	{
		return ( FALSE );
	}

	for( index = 2; index < 18; index++ )
	{
		if ( ! isxdigit( (U8) suffix[index] ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

S32
Mix_OpenOutput( struct MsgPort *replies, struct MixOutputOpen *prepared, const char *id )
{
	struct AudioPlaybackInfo info;
	struct AudioEndpoint endpoint;
	struct IOStdReq *io;

	U64 batch;
	U32 batchFrames;
	U32 bytes;
	S32 error;

	memset( & prepared->Request, 0, sizeof( prepared->Request ) );

	prepared->Request.Version = AUDIO_ENDPOINT_VERSION;
	prepared->Request.Direction = AUDIO_ENDPOINT_OUTPUT;
	io = & prepared->Request.IO;
	io->io_Message.mn_Length = sizeof( prepared->Request );
	io->io_Message.mn_ReplyPort = replies;

	strcpy( prepared->Request.ID, id );

	error = OpenDevice( AUDIO_DEVICE_NAME, AUDIO_UNIT_ENDPOINT, (PTR) io, AUDIO_OPEN_NO_RECONNECT );

	if ( error == IOERR_OPENFAIL )
	{
		error = OpenDevice( AUDIO_DEVICE_NAME, AUDIO_UNIT_ENDPOINT, (PTR) io, AUDIO_OPEN_NATIVE_PCM );
	}

	if ( error )
	{
		return ( error );
	}

	io->io_Command = AUDIO_CMD_QUERY_ENDPOINT;
	io->io_Data = & endpoint;
	io->io_Length = sizeof( endpoint );

	error = DoIO( (PTR) io );

	if ( ( error ) || ( io->io_Actual != sizeof( endpoint ) ) ||
		( ( endpoint.Transport != AUDIO_TRANSPORT_USB ) && ( endpoint.Transport != AUDIO_TRANSPORT_PCI ) ) )
	{
		goto bailout;
	}

	io->io_Command = AUDIO_CMD_GET_PLAYBACK_INFO;
	io->io_Data = & info;
	io->io_Length = sizeof( info );
	io->io_Offset = 0;

	error = DoIO( (PTR) io );

	if ( ( error ) || ( io->io_Actual != sizeof( info ) ) )
	{
		goto bailout;
	}

	bytes = AudioPCM_SampleBytes( info.Format.Encoding );

	if ( ( bytes < 2 ) || ( info.Format.Channels != MIX_CHANNELS ) ||
		( info.Format.SampleRate < MIX_MIN_RATE ) || ( info.Format.SampleRate > MIX_MAX_RATE ) ||
		( ! info.MaxQueuedWrites ) || ( ! info.IntervalUS ) || ( info.IntervalUS > 100000U ) ||
		( ! info.PacketsPerWrite ) || ( info.PacketsPerWrite > 1024U ) )
	{
		goto bailout;
	}

	batch = (U64) info.IntervalUS * info.PacketsPerWrite * info.Format.SampleRate;

	if ( batch < 1000000U )
	{
		goto bailout;
	}

	memcpy( prepared->Name, endpoint.Name, sizeof( prepared->Name ) );

	prepared->Name[sizeof( prepared->Name ) - 1] = 0;
	prepared->Transport = endpoint.Transport;
	prepared->Rate = info.Format.SampleRate;

	prepared->Bits = AudioPCM_ValidBits( info.Format.Encoding );

	prepared->Encoding = info.Format.Encoding;
	prepared->SampleBytes = bytes;
	// Allow one full batch at the highest supported source rate to fit in the queue.
	batchFrames = MIN( MIX_OUTPUT_FRAMES, info.Format.SampleRate * MIX_BATCH_MS / 1000U );
	prepared->BatchSamples = MIN( batch, (U64) batchFrames * 1000000U );
	prepared->Depth = MIN( info.MaxQueuedWrites, MIX_WRITES );
	prepared->DeviceVolume = !! ( io->io_Offset & AUDIO_PLAYBACK_DEVICE_VOLUME );
	io->io_Data = NULL;
	io->io_Length = 0;

	return ( 0 );

bailout:
	CloseDevice( (PTR) io );

	return ( error ? error : IOERR_NOCMD );
}

// --

void
Mix_AdoptOutput( struct MixOutput *output, const struct MixOutputOpen *prepared )
{
	U32 slot;

	output->Request = prepared->Request;
	output->Status.Rate = prepared->Rate;
	output->Status.Bits = prepared->Bits;
	output->Status.Transport = prepared->Transport;
	output->Status.State = MIX_STARTING;
	output->Encoding = prepared->Encoding;
	output->SampleBytes = prepared->SampleBytes;
	output->BatchSamples = prepared->BatchSamples;
	output->BatchPhase = 0;
	output->EmptyWrites = 0;
	output->Depth = prepared->Depth;
	output->DeviceVolume = prepared->DeviceVolume;

	output->PortScoped = ( prepared->Transport == AUDIO_TRANSPORT_USB ) && ( ! Mix_USBSerialID( output->Status.ID ) );

	memcpy( output->Status.Name, prepared->Name, sizeof( output->Status.Name ) );

	for( slot = 0; slot < output->Depth; slot++ )
	{
		output->Writes[slot].Request = output->Request;
	}
}

// --
