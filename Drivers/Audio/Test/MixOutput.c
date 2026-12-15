
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <string.h>
#include <devices/usb2pcm.h>
#include "MixTest.h"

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

	output->PortScoped = ( prepared->Transport == AUDIO_TRANSPORT_USB ) && ( ! Mix_USBSerialID( output->Status.ID ) );

	memcpy( output->Status.Name, prepared->Name, sizeof( output->Status.Name ) );

	for( slot = 0; slot < output->Depth; slot++ )
	{
		output->Writes[slot].Request = output->Request;
	}
}

// --

static void
Mix_AccountWrite( struct MixServer *server, struct MixWrite *write, S32 error )
{
	struct MixStream *client;

	U32 stream;

	for( stream = 0; stream < MIX_ENGINE_STREAMS; stream++ )
	{
		if ( write->Streams & ( 1U << stream ) )
		{
			client = & server->Streams[stream];
			client->Status.InFlight--;

			if ( error )
			{
				client->Status.FailedWrites++;
				client->Status.FailedFrames += write->SourceFrames[stream];
				client->Disrupted = TRUE;
			}
			else
			{
				client->Status.CompletedFrames += write->SourceFrames[stream];
			}
		}
	}

	write->Streams = 0;
}

// --

void
Mix_ForgetStreamWrites( struct MixServer *server, U32 stream )
{
	struct MixOutput *output;

	U32 route;
	U32 slot;
	U32 keep;

	keep = ~( 1U << stream );

	for( route = 0; route < MIX_OUTPUTS; route++ )
	{
		output = & server->Outputs[route];

		for( slot = 0; slot < output->Depth; slot++ )
		{
			output->Writes[slot].Streams &= keep;
		}
	}

	server->Streams[stream].Status.InFlight = 0;
}

// --

void
Mix_RetireOutput( struct MixServer *server, U32 route, S32 error )
{
	struct MixOutput *output;
	struct MixWrite *write;

	U32 slot;

	output = & server->Outputs[route - 1];
	output->Status.Error = error;
	output->NeedsSelection |= output->PortScoped;

	Mix_DropRoute( server, route );

	output->Status.State = MIX_RETIRING;

	if ( output->Active )
	{
		for( slot = 0; slot < output->Depth; slot++ )
		{
			write = & output->Writes[slot];

			if ( ( write->Active ) && ( ! write->Replied ) )
			{
				// Fail the logical write now. The worker still owns its buffer.
				Mix_AccountWrite( server, write, error );
			}
		}

		Mix_QueueAbort( server, output );
	}
}

// --

static void
Mix_ReapWrites( struct MixServer *server, U32 route )
{
	struct MixOutput *output;
	struct MixWrite *write;
	struct IOStdReq *io;

	U32 slot;
	S32 error;
	S32 failure;

	output = & server->Outputs[route - 1];
	failure = 0;

	for( slot = 0; slot < output->Depth; slot++ )
	{
		write = & output->Writes[slot];
		io = & write->Request.IO;

		if ( ! write->Active )
		{
			continue;
		}

		if ( write->Replied )
		{
			error = io->io_Error;
			output->Progress.Completed += MIN( io->io_Actual, io->io_Length ) / ( MIX_CHANNELS * output->SampleBytes );

			if ( ( output->Status.Transport == AUDIO_TRANSPORT_USB ) &&
				( io->io_Command == AUDIO_CMD_QUEUE_WRITE ) && ( io->io_Offset ) )
			{
				output->Progress.Gaps++;
				output->Progress.GapUS += io->io_Offset;
			}

			if ( ( ! error ) && ( io->io_Actual != io->io_Length ) )
			{
				error = AUDIO_ERR_SHORT_WRITE;
			}

			Mix_AccountWrite( server, write, error );

			write->Active = FALSE;
			output->Active--;

			if ( error == AUDIO_ERR_SHORT_WRITE )
			{
				output->Status.ShortWrites++;
			}

			if ( ( error == AUDIO_ERR_SHORT_WRITE ) && ( ! io->io_Actual ) )
			{
				output->EmptyWrites++;
			}
			else
			{
				output->EmptyWrites = 0;
			}

			if ( output->Status.State == MIX_STARTING )
			{
				if ( ( ! error ) || ( ( error == AUDIO_ERR_SHORT_WRITE ) && ( io->io_Actual ) ) )
				{
					output->Status.State = MIX_READY;
					output->WasReady = TRUE;
					output->NeedsSelection = FALSE;
					output->LastUse = server->Tick;

					if ( server->PausedDefault == route )
					{
						server->PausedDefault = 0;
					}
				}
				else
				{
					failure = error;
				}
			}
			else if ( ( output->Status.State == MIX_READY ) && ( error ) &&
				( ( error != AUDIO_ERR_SHORT_WRITE ) || ( output->EmptyWrites == MIX_MAX_EMPTY_WRITES ) ) )
			{
				failure = error;
			}
		}
		else if ( ( ! failure ) && ( output->Status.State != MIX_RETIRING ) &&
			( server->Tick - write->Started >= MIX_OUTPUT_TIMEOUT ) )
		{
			failure = IOERR_ABORTED;
		}
	}

	if ( failure )
	{
		Mix_RetireOutput( server, route, failure );
	}
}

// --

static void
Mix_Submit( struct MixServer *server, struct MixOutput *output, struct MixWrite *write, U32 route, U32 mask )
{
	struct IOStdReq *io;

	U32 batch;
	U32 frames;

	batch = output->BatchSamples + output->BatchPhase;
	frames = batch / 1000000U;
	output->BatchPhase = batch % 1000000U;
	io = & write->Request.IO;
	io->io_Command = ( output->Depth > 1 ) ? AUDIO_CMD_QUEUE_WRITE : CMD_WRITE;
	io->io_Data = write->PCM;
	io->io_Length = frames * MIX_CHANNELS * output->SampleBytes;
	io->io_Actual = 0;
	io->io_Error = 0;
	io->io_Offset = 0;
	write->Started = server->Tick;
	write->Active = TRUE;
	output->Active++;
	output->Progress.Submitted += frames;

	Mix_RenderFrames( server, output, write, route, frames, mask );

	Mix_QueueWrite( server, output, write );
}

// --

static U32
Mix_SelectBatch( struct MixServer *server, const struct MixOutput *output, U32 route, U32 *underruns )
{
	const struct MixStream *stream;

	U32 frames;
	U32 rate;
	U32 needed;
	U32 mask;
	U32 shortMask;
	U32 index;
	U32 bit;

	frames = ( output->BatchSamples + output->BatchPhase ) / 1000000U;
	rate = output->Status.Rate;
	mask = 0;
	shortMask = 0;
	*underruns = 0;

	for( index = 0; index < MIX_ENGINE_STREAMS; index++ )
	{
		stream = & server->Streams[index];

		if ( ( ! stream->Status.Token ) || ( Mix_ActiveRoute( server, stream ) != route ) )
		{
			continue;
		}

		bit = 1U << index;
		needed = ( frames * stream->Status.Rate + rate - 1 ) / rate;

		if ( Mix_NeedsFilter( stream->Status.Rate, rate ) )
		{
			needed += MIX_FILTER_RADIUS;
		}

		if ( ( stream->Status.Frames ) &&
			( ( stream->Status.Frames >= needed ) || ( stream->State == MIX_STREAM_DRAINING ) ) )
		{
			mask |= bit;
		}
		else if ( ( stream->LastOutput == route ) && ( stream->State == MIX_STREAM_PLAYING ) )
		{
			*underruns |= bit;

			if ( stream->Status.Frames )
			{
				shortMask |= bit;
			}
		}
	}

	if ( ( ( ! mask ) && ( output->Active ) ) || ( ( *underruns ) && ( output->Active > 1 ) ) )
	{
		// Use the queued playback time to let producers complete their next batch.
		*underruns = 0;

		return ( 0 );
	}

	return ( mask | shortMask );
}

// --

void
Mix_ServiceOutput( struct MixServer *server, U32 route )
{
	struct MixOutput *output;
	struct MixStream *stream;

	U32 slot;
	U32 index;
	U32 mask;
	U32 underruns;

	output = & server->Outputs[route - 1];

	if ( output->Status.State == MIX_OPENING )
	{
		if ( server->Tick - output->LastAttempt >= MIX_OPEN_TIMEOUT )
		{
			output->Status.State = MIX_OPEN_TIMED_OUT;
			output->Status.Error = IOERR_ABORTED;
		}

		return;
	}

	if ( ( output->Status.State == MIX_CLOSED ) || ( output->Status.State == MIX_IDLE ) ||
		( output->Status.State == MIX_OPEN_TIMED_OUT ) || ( output->Status.State == MIX_CLOSING ) )
	{
		return;
	}

	Mix_ReapWrites( server, route );

	if ( output->Status.State == MIX_RETIRING )
	{
		if ( ( ! output->Active ) && ( ! output->Cancelling ) )
		{
			Mix_QueueClose( server, output, MIX_CLOSED );
		}

		return;
	}

	if ( output->Status.State == MIX_STARTING )
	{
		if ( ! output->Active )
		{
			Mix_Submit( server, output, & output->Writes[0], route, 0 );
		}

		return;
	}

	if ( output->Active )
	{
		output->LastUse = server->Tick;
	}

	for( index = 0; index < MIX_ENGINE_STREAMS; index++ )
	{
		stream = & server->Streams[index];

		// Keep port-based reservations open so a replacement cannot take them over.
		if ( ( stream->Status.Token ) && ( ( stream->Status.Frames ) || ( output->PortScoped ) ) &&
			( Mix_ActiveRoute( server, stream ) == route ) )
		{
			output->LastUse = server->Tick;
			break;
		}
	}

	if ( server->Tick - output->LastUse >= MIX_IDLE_TICKS )
	{
		Mix_QueueClose( server, output, MIX_IDLE );

		return;
	}

	for( slot = 0; slot < output->Depth; slot++ )
	{
		if ( output->Writes[slot].Active )
		{
			continue;
		}

		mask = Mix_SelectBatch( server, output, route, & underruns );

		if ( mask )
		{
			Mix_Submit( server, output, & output->Writes[slot], route, mask );
		}

		for( index = 0; underruns; index++, underruns >>= 1 )
		{
			if ( underruns & 1 )
			{
				stream = & server->Streams[index];
				stream->LastOutput = 0;
				stream->Status.Underruns++;
			}
		}
	}
}

// --
