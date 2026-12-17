
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <interfaces/utility.h>
#include "MixTest.h"

// --

static BOOL
Mix_RouteReady( const struct MixServer *server, U32 route )
{
	return ( ( route > MIX_FOLLOW ) && ( route <= MIX_OUTPUTS ) &&
		( server->Outputs[route - 1].Status.State == MIX_READY ) );
}

// --

static U32
Mix_RouteRank( const struct MixServer *server, U32 route )
{
	if ( ( server->Discover ) && ( server->Outputs[route - 1].Status.Transport != AUDIO_TRANSPORT_USB ) )
	{
		return ( route + MIX_OUTPUTS );
	}

	return ( route );
}

// --

static U32
Mix_DefaultRoute( const struct MixServer *server )
{
	U32 route;
	U32 best;

	if ( server->PausedDefault )
	{
		return ( Mix_RouteReady( server, server->PausedDefault ) ? server->PausedDefault : MIX_FOLLOW );
	}

	if ( server->Default != MIX_FOLLOW )
	{
		return ( Mix_RouteReady( server, server->Default ) ? server->Default : MIX_FOLLOW );
	}

	best = MIX_FOLLOW;

	for( route = 1; route <= MIX_OUTPUTS; route++ )
	{
		if ( ( Mix_RouteReady( server, route ) ) &&
			( ( ! best ) || ( Mix_RouteRank( server, route ) < Mix_RouteRank( server, best ) ) ) )
		{
			best = route;
		}
	}

	return ( best );
}

// --

U32
Mix_ActiveRoute( const struct MixServer *server, const struct MixStream *stream )
{
	if ( stream->Status.Selected == MIX_FOLLOW )
	{
		return ( Mix_DefaultRoute( server ) );
	}

	return ( Mix_RouteReady( server, stream->Status.Selected ) ? stream->Status.Selected : MIX_FOLLOW );
}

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

static void
Mix_WakeOutput( struct MixServer *server, U32 route )
{
	struct MixOutput *output;

	output = & server->Outputs[route - 1];

	if ( output->NeedsSelection )
	{
		return;
	}

	if ( ( output->Status.State == MIX_IDLE ) ||
		( ( output->Status.State == MIX_CLOSED ) && ( server->Tick - output->LastAttempt >= MIX_RETRY_TICKS ) &&
		  ( ( output->Status.Error == IOERR_UNITBUSY ) || ( Mix_USBSerialID( output->Status.ID ) ) ) ) )
	{
		Mix_BeginOpen( server, output );
	}
}

// --

static void
Mix_WakeStream( struct MixServer *server, const struct MixStream *stream )
{
	U32 route;
	U32 active;
	U32 rank;

	route = stream->Status.Selected ? stream->Status.Selected : server->Default;

	if ( ! route )
	{
		route = server->PausedDefault;
	}

	if ( route )
	{
		Mix_WakeOutput( server, route );

		return;
	}

	active = Mix_DefaultRoute( server );

	rank = active ? Mix_RouteRank( server, active ) : 2U * MIX_OUTPUTS + 1U;

	for( route = 1; route <= MIX_OUTPUTS; route++ )
	{
		if ( Mix_RouteRank( server, route ) < rank )
		{
			Mix_WakeOutput( server, route );
		}
	}
}

// --

static S32
Mix_PrepareRoute( struct MixServer *server, U32 route, BOOL reopen )
{
	struct MixOutput *output;

	if ( ( ! route ) || ( route > MIX_OUTPUTS ) )
	{
		return ( MIX_UNAVAILABLE );
	}

	output = & server->Outputs[route - 1];

	if ( output->Status.State == MIX_READY )
	{
		output->LastUse = server->Tick;

		return ( MIX_OK );
	}

	if ( ( output->Status.ID[0] ) &&
		( ( output->Status.State == MIX_IDLE ) || ( ( output->Status.State == MIX_CLOSED ) && ( reopen ) ) ) )
	{
		Mix_BeginOpen( server, output );
	}

	if ( ( output->Status.State == MIX_OPENING ) || ( output->Status.State == MIX_STARTING ) ||
		( ( output->Status.State == MIX_CLOSING ) && ( output->CloseState == MIX_IDLE ) ) )
	{
		return ( MIX_RETRY );
	}

	return ( output->Status.Error == IOERR_UNITBUSY ? MIX_BUSY : MIX_UNAVAILABLE );
}

// --

static S32
Mix_PrepareSelection( struct MixServer *server, const struct MixStream *stream, U32 selected, BOOL reopen )
{
	U32 route;

	if ( selected )
	{
		return ( Mix_PrepareRoute( server, selected, reopen ) );
	}

	if ( ( ! stream->Status.Token ) || ( ! Mix_ActiveRoute( server, stream ) ) )
	{
		return ( MIX_OK );
	}

	route = server->PausedDefault ? server->PausedDefault : server->Default;

	return ( route ? Mix_PrepareRoute( server, route, FALSE ) : MIX_OK );
}

// --

static U32
Mix_NextRevision( U32 revision )
{
	return ( ( revision + 1U ) ? revision + 1U : 1U );
}

// --

static BOOL
Mix_ClaimRoute( const struct MixServer *server, U32 *latest, struct MixMessage *message )
{
	if ( ! message->Revision )
	{
		*latest = Mix_NextRevision( *latest );
		message->Revision = *latest;
		message->Epoch = server->Epoch;

		return ( TRUE );
	}

	if ( ( message->Epoch != server->Epoch ) || ( message->Revision != *latest ) )
	{
		message->Result = MIX_SUPERSEDED;

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static void
Mix_ClearQueue( struct MixStream *stream )
{
	stream->Status.DiscardedFrames += stream->Status.Frames;
	stream->Disrupted |= stream->Status.Frames != 0;
	stream->Status.Frames = 0;
	stream->Read = 0;
	stream->History = 0;
	stream->Phase = 0;
	stream->PhaseRemainder = 0;
	stream->LastOutput = 0;
}

// --

void
Mix_DropRoute( struct MixServer *server, U32 route )
{
	struct MixStream *stream;

	U32 index;
	BOOL pause;

	pause = FALSE;

	for( index = 0; index < MIX_ENGINE_STREAMS; index++ )
	{
		stream = & server->Streams[index];

		if ( Mix_ActiveRoute( server, stream ) == route )
		{
			Mix_ClearQueue( stream );

			if ( ( index < MIX_STREAMS ) && ( stream->Status.Token ) && ( stream->Status.Selected == MIX_FOLLOW ) )
			{
				pause = TRUE;
			}
		}
	}

	if ( ( pause ) && ( server->PauseOnLoss ) && ( server->Default == MIX_FOLLOW ) )
	{
		server->PausedDefault = route;
	}
}

// --

U32
Mix_FreeFrames( const struct MixStream *stream )
{
	U32 limit;

	// Leave room behind the read cursor for the downsampling filter.
	limit = MIN( MIX_QUEUE_FRAMES - MIX_FILTER_RADIUS, stream->Status.Rate * MIX_QUEUE_MS / 1000U );

	return ( limit - MIN( limit, stream->Status.Frames ) );
}

// --

static U32
Mix_CopyQueuedFrames( struct MixStream *stream, U32 position, const void *samples, U32 frames )
{
	U32 first;

	first = MIN( frames, MIX_QUEUE_FRAMES - position );

	memcpy( & stream->Queue[position], samples, first * MIX_FRAME_BYTES );

	if ( first < frames )
	{
		memcpy( stream->Queue, (const U8 *) samples + first * MIX_FRAME_BYTES, ( frames - first ) * MIX_FRAME_BYTES );
	}

	return ( ( position + frames ) % MIX_QUEUE_FRAMES );
}

// --

static void
Mix_Queue( struct MixServer *server, struct MixStream *stream, struct MixMessage *message )
{
	const struct MixExtendedMessage *extended;

	U32 maximum;
	U32 frames;
	U32 position;
	U32 first;

	maximum = ( message->Message.mn_Length == sizeof( *extended ) ) ? MIX_EXTENDED_FRAMES : MIX_MESSAGE_FRAMES;

	if ( ( ! message->Frames ) || ( message->Frames > maximum ) || ( stream->State != MIX_STREAM_PLAYING ) )
	{
		message->Result = MIX_INVALID;
		return;
	}

	Mix_WakeStream( server, stream );

	if ( ! Mix_ActiveRoute( server, stream ) )
	{
		message->Result = MIX_UNAVAILABLE;
		return;
	}

	frames = Mix_FreeFrames( stream );
	frames = MIN( message->Frames, frames );

	if ( ! frames )
	{
		message->Result = MIX_RETRY;
		return;
	}

	position = ( stream->Read + stream->Status.Frames ) % MIX_QUEUE_FRAMES;
	first = MIN( frames, MIX_MESSAGE_FRAMES );

	position = Mix_CopyQueuedFrames( stream, position, & message->Data.Samples, first );

	if ( first < frames )
	{
		extended = (const struct MixExtendedMessage *) message;

		Mix_CopyQueuedFrames( stream, position, & extended->Samples, frames - first );
	}

	stream->Status.Frames += frames;
	stream->Status.AcceptedFrames += frames;
	message->Accepted = frames;
}

// --

static U32
Mix_FindStream( const struct MixServer *server )
{
	const struct MixStream *stream;

	U32 index;

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		stream = & server->Streams[index];

		if ( ! stream->Status.Token )
		{
			return ( index );
		}
	}

	return ( MIX_STREAMS );
}

// --

static struct MixAppSettings *
Mix_FindApp( struct MixServer *server, const char *id, BOOL create )
{
	struct MixAppSettings *empty;
	struct MixAppSettings *app;

	U32 index;

	empty = NULL;

	for( index = 0; index < MIX_APP_COUNT; index++ )
	{
		app = & server->Apps[index];

		if ( ! strcmp( app->ID, id ) )
		{
			return ( app );
		}

		if ( ( ! empty ) && ( ! app->ID[0] ) )
		{
			empty = app;
		}
	}

	if ( ( create ) && ( empty ) )
	{
		strcpy( empty->ID, id );

		empty->Gain = 100;

		return ( empty );
	}

	return ( NULL );
}

// --

static void
Mix_ResetStream( struct MixServer *server, U32 slot )
{
	struct MixStream *stream;

	stream = & server->Streams[slot];

	Mix_ReplyWaiter( stream, MIX_STALE );

	Mix_ClearQueue( stream );

	Mix_ForgetStreamWrites( server, slot );

	stream->Status.Token = 0;
	stream->Peak = 0;
	stream->RouteRevision = Mix_NextRevision( stream->RouteRevision );
	stream->Status.Rate = 0;
	stream->Status.Name[0] = 0;
	stream->Status.AppID[0] = 0;

	if ( slot < MIX_STREAMS )
	{
		stream->Status.Selected = server->Slots[slot].Selected;
		stream->Status.Gain = server->Slots[slot].Gain;
		stream->Status.Muted = server->Slots[slot].Muted;
	}
	else
	{
		stream->Status.Selected = MIX_FOLLOW;
	}
}

// --

static void
Mix_StartStream( struct MixServer *server, struct MixMessage *message )
{
	struct MixStream *stream;
	const struct MixStreamStatus *status;
	const struct MixAppSettings *app;

	U32 index;
	U32 slot;
	BOOL automatic;

	message->Data.Client.AppID[sizeof( message->Data.Client.AppID ) - 1] = 0;
	message->Data.Client.Name[sizeof( message->Data.Client.Name ) - 1] = 0;
	automatic = message->Stream == MIX_ANY_STREAM;
	slot = automatic ? Mix_FindStream( server ) : message->Stream;

	if ( slot >= MIX_STREAMS )
	{
		message->Result = automatic ? MIX_BUSY : MIX_INVALID;
		return;
	}

	stream = & server->Streams[slot];

	if ( stream->Status.Token )
	{
		message->Result = MIX_BUSY;
		return;
	}

	if ( ( message->Rate < MIX_MIN_RATE ) || ( message->Rate > MIX_MAX_RATE ) ||
		( ( automatic ) && ( ! message->Data.Client.AppID[0] ) ) )
	{
		message->Result = MIX_INVALID;
		return;
	}

	if ( automatic )
	{
		stream->Status.Selected = MIX_FOLLOW;
		stream->Status.Gain = 100;
		stream->Status.Muted = FALSE;

		app = Mix_FindApp( server, message->Data.Client.AppID, FALSE );

		if ( app )
		{
			stream->Status.Gain = app->Gain;
			stream->Status.Muted = !! app->Muted;
		}
		else
		{
			for( index = 0; index < MIX_STREAMS; index++ )
			{
				status = & server->Streams[index].Status;

				if ( ! strcmp( status->AppID, message->Data.Client.AppID ) )
				{
					stream->Status.Gain = status->Gain;
					stream->Status.Muted = status->Muted;
					break;
				}
			}
		}
	}

	strcpy( stream->Status.AppID, message->Data.Client.AppID );

	strcpy( stream->Status.Name, message->Data.Client.Name );

	if ( ! ++server->NextToken )
	{
		server->NextToken++;
	}

	stream->Status.Token = server->NextToken;
	stream->RouteRevision = Mix_NextRevision( stream->RouteRevision );
	stream->LastClient = server->Tick;
	stream->Status.Rate = message->Rate;
	stream->Status.DiscardedFrames = 0;
	stream->Status.FailedWrites = 0;
	stream->Status.Underruns = 0;
	stream->Status.AcceptedFrames = 0;
	stream->Status.CompletedFrames = 0;
	stream->Status.FailedFrames = 0;
	stream->TargetRate = 0;
	stream->Gain = stream->Status.Muted ? 0 : (S32) stream->Status.Gain * MIX_GAIN_SCALE;
	stream->TargetGain = stream->Gain;
	stream->RampFrames = 0;
	stream->State = MIX_STREAM_PLAYING;
	stream->Disrupted = FALSE;
	message->Stream = slot;
	message->Token = stream->Status.Token;
	message->Epoch = server->Epoch;
	message->Value = MIX_EXTENDED_FRAMES;
}

// --

static void
Mix_ClientRoute( struct MixServer *server, struct MixStream *stream, struct MixMessage *message )
{
	U32 route;
	BOOL reopen;

	reopen = ! message->Revision;

	if ( ! Mix_ClaimRoute( server, & stream->RouteRevision, message ) )
	{
		return;
	}

	message->Data.ID[AUDIO_ENDPOINT_ID_SIZE - 1] = 0;

	route = MIX_FOLLOW;

	if ( message->Data.ID[0] )
	{
		route = Mix_FindOutput( server, message->Data.ID );

		if ( ! route )
		{
			message->Result = MIX_UNAVAILABLE;

			return;
		}
	}

	message->Result = Mix_PrepareSelection( server, stream, route, reopen );

	if ( message->Result == MIX_OK )
	{
		stream->Status.Selected = route;
	}
}

// --

void
Mix_GetStreamRoute( const struct MixServer *server, const struct MixStream *stream, struct USB2MixerRoute *result )
{
	U32 route;

	memset( result, 0, sizeof( *result ) );

	route = stream->Status.Selected;

	if ( route )
	{
		strcpy( result->Selected, server->Outputs[route - 1].Status.ID );
	}

	route = Mix_ActiveRoute( server, stream );

	if ( route )
	{
		strcpy( result->Active, server->Outputs[route - 1].Status.ID );
	}
}

// --

static void
Mix_StreamRequest( struct MixServer *server, struct MixStream *stream, struct MixMessage *message )
{
	if ( ( message->Epoch != server->Epoch ) || ( ! message->Token ) || ( message->Token != stream->Status.Token ) )
	{
		message->Result = MIX_STALE;
		return;
	}

	stream->LastClient = server->Tick;

	switch( message->Operation )
	{
		case MIX_SAMPLES:
		{
			Mix_Queue( server, stream, message );
			break;
		}

		case MIX_CLIENT_ROUTE:
		{
			Mix_ClientRoute( server, stream, message );
			break;
		}

		case MIX_CLIENT_STATUS:
		{
			Mix_GetStreamRoute( server, stream, & message->Data.Route );
			break;
		}

		case MIX_CLIENT_WAIT:
		{
			Mix_StartWait( server, stream, message );

			if ( ( message->Result == MIX_DEFERRED ) && ( message->Value & USB2_MIXER_WAIT_WRITABLE ) &&
				( stream->State == MIX_STREAM_PLAYING ) )
			{
				Mix_WakeStream( server, stream );
			}

			break;
		}

		case MIX_CLIENT_PROGRESS:
		{
			message->Data.Progress.Accepted = stream->Status.AcceptedFrames;
			message->Data.Progress.Completed = stream->Status.CompletedFrames;
			message->Data.Progress.Discarded = stream->Status.DiscardedFrames;
			message->Data.Progress.Failed = stream->Status.FailedFrames;
			message->Data.Progress.Queued = stream->Status.Frames;
			message->Data.Progress.WritesInFlight = stream->Status.InFlight;
			message->Data.Progress.Underruns = stream->Status.Underruns;
			break;
		}

		case MIX_DRAIN:
		{
			if ( stream->State == MIX_STREAM_FLUSHING )
			{
				message->Result = MIX_BUSY;

				break;
			}

			stream->State = MIX_STREAM_DRAINING;

			if ( ( stream->Status.Frames ) || ( stream->Status.InFlight ) )
			{
				message->Result = MIX_RETRY;
			}
			else if ( stream->Disrupted )
			{
				message->Result = MIX_DROPPED;
			}

			break;
		}

		case MIX_FLUSH:
		{
			if ( stream->State != MIX_STREAM_FLUSHING )
			{
				Mix_ClearQueue( stream );

				stream->State = MIX_STREAM_FLUSHING;
			}

			if ( stream->Status.InFlight )
			{
				message->Result = MIX_RETRY;
			}
			else
			{
				stream->State = MIX_STREAM_PLAYING;
				stream->Disrupted = FALSE;
			}

			break;
		}

		case MIX_STOP:
		{
			Mix_ResetStream( server, message->Stream );
			break;
		}

		default:
		{
			message->Result = MIX_INVALID;
			break;
		}
	}
}

// --

static void
Mix_RequestOpen( struct MixServer *server, struct MixMessage *message )
{
	struct MixOutput *output;

	U32 route;
	BOOL attach;

	route = message->Value;
	attach = message->Operation == MIX_ATTACH;

	if ( ( ! route ) || ( route > MIX_OUTPUTS ) )
	{
		message->Result = MIX_INVALID;
		return;
	}

	output = & server->Outputs[route - 1];

	if ( ( output->Status.State != MIX_CLOSED ) && ( output->Status.State != MIX_IDLE ) )
	{
		message->Result = MIX_BUSY;
		return;
	}

	if ( attach )
	{
		message->Data.ID[AUDIO_ENDPOINT_ID_SIZE - 1] = 0;

		if ( ( output->Status.ID[0] ) || ( ! message->Data.ID[0] ) ||
			( Mix_FindOutput( server, message->Data.ID ) ) )
		{
			message->Result = MIX_INVALID;
			return;
		}

		strcpy( output->Status.ID, message->Data.ID );
	}

	if ( ! output->Status.ID[0] )
	{
		message->Result = MIX_UNAVAILABLE;

		return;
	}

	Mix_BeginOpen( server, output );
}

// --

static void
Mix_TestSound( struct MixServer *server, struct MixMessage *message )
{
	struct MixStream *stream;

	S32 sample;
	U32 fade;
	U32 phase;
	U32 frame;
	U32 route;
	BOOL reopen;

	stream = & server->Streams[MIX_TEST_STREAM];
	reopen = ( message->Value ) && ( ! message->Revision );

	if ( ! Mix_ClaimRoute( server, & server->TestRevision, message ) )
	{
		return;
	}

	if ( ( stream->Status.Token ) || ( stream->Status.InFlight ) )
	{
		message->Result = MIX_BUSY;
		return;
	}

	route = message->Value ? message->Value : server->Default;

	if ( route )
	{
		message->Result = Mix_PrepareRoute( server, route, reopen );
	}
	else if ( ! Mix_DefaultRoute( server ) )
	{
		// An automatic default may wake either saved endpoint.
		Mix_WakeStream( server, stream );

		message->Result = MIX_RETRY;
	}

	if ( message->Result != MIX_OK )
	{
		return;
	}

	stream->Status.Selected = message->Value;
	stream->Status.Rate = 32000;
	stream->Status.Gain = 100;
	stream->Status.Frames = MIX_TEST_FRAMES;
	stream->Status.Token = 1;
	stream->LastClient = server->Tick;
	stream->Read = 0;
	stream->History = 0;
	stream->Phase = 0;
	stream->TargetRate = 0;
	stream->Gain = 100 * MIX_GAIN_SCALE;
	stream->TargetGain = stream->Gain;
	stream->RampFrames = 0;
	stream->State = MIX_STREAM_DRAINING;
	phase = 0;

	for( frame = 0; frame < MIX_TEST_FRAMES; frame++ )
	{
		fade = MIN( 128, MIN( frame, MIX_TEST_FRAMES - frame - 1 ) );
		sample = (S32) ( phase * 12000U / stream->Status.Rate ) - 6000;
		sample = ( 3000 - abs( sample ) ) * (S32) fade / 128;
		phase = ( phase + 523 ) % stream->Status.Rate;
		stream->Queue[frame][0] = sample;
		stream->Queue[frame][1] = sample;
	}
}

// --

static void
Mix_AppControl( struct MixServer *server, struct MixMessage *message )
{
	struct MixStreamStatus *status;
	struct MixAppSettings *app;
	const char *id;

	U32 index;

	if ( ( message->Operation == MIX_GAIN ) && ( message->Value > 100 ) )
	{
		message->Result = MIX_INVALID;
		return;
	}

	status = & server->Streams[message->Stream].Status;
	id = status->AppID;

	if ( id[0] )
	{
		app = Mix_FindApp( server, id, TRUE );

		if ( app )
		{
			app->Gain = ( message->Operation == MIX_GAIN ) ? message->Value : status->Gain;
			app->Muted = ( message->Operation == MIX_MUTE ) ? !! message->Value : status->Muted;
		}
	}
	else if ( message->Operation == MIX_GAIN )
	{
		server->Slots[message->Stream].Gain = message->Value;
	}
	else
	{
		server->Slots[message->Stream].Muted = !! message->Value;
	}


	for( index = 0; index < MIX_STREAMS; index++ )
	{
		status = & server->Streams[index].Status;

		if ( ( index == message->Stream ) || ( ( id[0] ) && ( ! strcmp( id, status->AppID ) ) ) )
		{
			if ( message->Operation == MIX_GAIN )
			{
				status->Gain = message->Value;
			}
			else
			{
				status->Muted = !! message->Value;
			}
		}
	}
}

// --

static U32
Mix_VisibleRoute( U32 route, U32 count )
{
	return ( route <= count ? route : MIX_FOLLOW );
}

// --

static void
Mix_Status( const struct MixServer *server, struct MixMessage *message )
{
	struct MixStatus *status;
	struct MixOutputStatus *output;
	const struct MixStream *stream;

	U32 count;
	U32 index;

	status = & message->Data.Status;
	count = ( message->Operation == MIX_STATUS_ALL ) ? MIX_OUTPUTS : MIX_LEGACY_OUTPUTS;
	status->Default = Mix_VisibleRoute( server->Default, count );
	status->ActiveDefault = Mix_VisibleRoute( Mix_DefaultRoute( server ), count );
	status->Epoch = server->Epoch;
	status->Master = server->Master;
	status->MasterMuted = server->MasterMuted;
	status->ControlsVersion = 1;
	status->MeterVersion = 1;
	status->PausedDefault = Mix_VisibleRoute( server->PausedDefault, count );
	status->AutoOutputs = 0;
	status->PauseOnLoss = server->PauseOnLoss;
	status->Discover = server->Discover;

	memcpy( status->Slots, server->Slots, sizeof( server->Slots ) );

	memcpy( status->Apps, server->Apps, sizeof( server->Apps ) );

	for( index = 0; index < count; index++ )
	{
		output = index < MIX_LEGACY_OUTPUTS ? & status->Outputs[index] : & status->ExtraOutputs[index - MIX_LEGACY_OUTPUTS];
		*output = server->Outputs[index].Status;
		status->OutputProgress[index] = server->Outputs[index].Progress;
		status->OutputLevel[index] = server->Outputs[index].Level;
		status->OutputPeak[index] = ( server->Tick - server->Outputs[index].PeakTick <= 2 )
			? server->Outputs[index].Peak : 0;

		if ( server->Outputs[index].Discovered )
		{
			status->AutoOutputs |= 1U << index;
		}
	}

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		stream = & server->Streams[index];
		status->Slots[index].Selected = Mix_VisibleRoute( server->Slots[index].Selected, count );
		status->Streams[index] = stream->Status;
		status->ProgramPeak[index] = ( ( stream->Status.Rate ) && ( server->Tick - stream->PeakTick <= 2 ) )
			? stream->Peak : 0;
		status->Streams[index].Selected = Mix_VisibleRoute( stream->Status.Selected, count );
		status->Streams[index].Active = Mix_VisibleRoute( Mix_ActiveRoute( server, stream ), count );
	}
}

// --

static void
Mix_Request( struct MixServer *server, struct MixMessage *message )
{
	struct MixStream *stream;

	BOOL reopen;

	message->Accepted = 0;
	message->Result = MIX_OK;
	reopen = ! message->Revision;

	switch( message->Operation )
	{
		case MIX_START:
		{
			Mix_StartStream( server, message );

			return;
		}

		case MIX_STOP_SERVER:
		{
			server->Closing = TRUE;
			return;
		}

		case MIX_STATUS:
		case MIX_STATUS_ALL:
		{
			Mix_Status( server, message );

			return;
		}

		case MIX_DEFAULT:
		{
			if ( ! Mix_ClaimRoute( server, & server->DefaultRevision, message ) )
			{
				return;
			}

			message->Result = ( message->Value == MIX_FOLLOW ) ? MIX_OK : Mix_PrepareRoute( server, message->Value, reopen );

			if ( message->Result == MIX_OK )
			{
				server->Default = message->Value;
				server->PausedDefault = 0;
			}

			return;
		}

		case MIX_LOSS_POLICY:
		{
			server->PauseOnLoss = !! message->Value;

			if ( ! server->PauseOnLoss )
			{
				server->PausedDefault = 0;
			}

			return;
		}

		case MIX_MASTER:
		case MIX_MASTER_MUTE:
		case MIX_SAVE_MASTER:
		{
			if ( ( message->Operation != MIX_SAVE_MASTER ) &&
				( message->Value > ( ( message->Operation == MIX_MASTER ) ? 100U : 1U ) ) )
			{
				message->Result = MIX_INVALID;
			}
			else if ( ! Mix_SetSpeaker( server, message->Operation, message->Value ) )
			{
				message->Result = MIX_UNAVAILABLE;
			}

			return;
		}

		case MIX_OUTPUT_GAIN:
		case MIX_OUTPUT_MUTE:
		{
			struct MixOutput *output;

			if ( ( message->Stream >= MIX_OUTPUTS ) ||
				( message->Value > ( ( message->Operation == MIX_OUTPUT_GAIN ) ? 100U : 1U ) ) )
			{
				message->Result = MIX_INVALID;

				return;
			}

			output = &server->Outputs[message->Stream];

			if ( ( message->GuardEpoch != server->Epoch ) ||
				( ! output->Status.ID[0] ) ||
				( strncmp( output->Status.ID, message->Data.ID, sizeof( output->Status.ID ) ) ) )
			{
				message->Result = MIX_STALE;

				return;
			}

			output->Level = ( message->Operation == MIX_OUTPUT_GAIN )
				? ( output->Level & USB2_AHI_PLAYBACK_MUTED ) | ( 100U - message->Value )
				: ( output->Level & ~USB2_AHI_PLAYBACK_MUTED ) | ( message->Value ? USB2_AHI_PLAYBACK_MUTED : 0 );

			return;
		}

		case MIX_TEST_SOUND:
		{
			Mix_TestSound( server, message );

			return;
		}

		case MIX_REOPEN:
		case MIX_ATTACH:
		{
			Mix_RequestOpen( server, message );

			return;
		}

		default:
		{
			break;
		}
	}

	if ( message->Stream >= MIX_STREAMS )
	{
		message->Result = MIX_INVALID;
		return;
	}

	stream = & server->Streams[message->Stream];

	if ( ( message->GuardEpoch ) &&
		( ( message->GuardEpoch != server->Epoch ) || ( message->Token != stream->Status.Token ) ) )
	{
		message->Result = MIX_STALE;

		return;
	}

	if ( ( message->Operation == MIX_GAIN ) || ( message->Operation == MIX_MUTE ) )
	{
		Mix_AppControl( server, message );
	}
	else if ( message->Operation == MIX_ROUTE )
	{
		if ( ! Mix_ClaimRoute( server, & stream->RouteRevision, message ) )
		{
			return;
		}

		message->Result = Mix_PrepareSelection( server, stream, message->Value, reopen );

		if ( message->Result == MIX_OK )
		{
			stream->Status.Selected = message->Value;

			if ( ! stream->Status.AppID[0] )
			{
				server->Slots[message->Stream].Selected = message->Value;
			}
		}
	}
	else
	{
		Mix_StreamRequest( server, stream, message );
	}
}

// --

static void
Mix_Receive( struct MixServer *server, BOOL running )
{
	struct MixMessage *message;

	U32 count;
	BOOL reply;

	count = 0;

	while (( message = (PTR) GetMsg( server->Port ) ))
	{
		reply = TRUE;

		if ( ( message->Message.mn_Length == sizeof( *message ) ) ||
			( ( message->Message.mn_Length == sizeof( struct MixExtendedMessage ) ) && ( message->Operation == MIX_SAMPLES ) ) )
		{
			if ( ( running ) && ( ! server->Closing ) )
			{
				Mix_Request( server, message );

				reply = message->Result != MIX_DEFERRED;
			}
			else
			{
				message->Result = MIX_SHUTDOWN;
			}
		}

		if ( reply )
		{
			ReplyMsg( & message->Message );
		}

		if ( ( running ) && ( ++count == 16 ) )
		{
			// Give playback a turn when several clients send control messages at once.
			Signal( server->Port->mp_SigTask, 1UL << server->Port->mp_SigBit );
			break;
		}
	}
}

// --

static void
Mix_ArmTimer( struct MixServer *server )
{
	server->Timer.Request.io_Command = TR_ADDREQUEST;
	server->Timer.Time.Seconds = 0;
	server->Timer.Time.Microseconds = MIX_TICK_US;

	SendIO( & server->Timer.Request );
}

// --

static S32
Mix_RunServer( struct MixServer *server )
{
	struct MixStream *stream;
	struct Task *task;

	S32 priority;
	S32 result;
	U32 mask;
	U32 index;

	mask = ( 1UL << server->Port->mp_SigBit ) | ( 1UL << server->Replies->mp_SigBit ) |
		( 1UL << server->ScanReplies->mp_SigBit ) | ( 1UL << server->IOReplies->mp_SigBit ) | SIGBREAKF_CTRL_C;

	if ( server->USBEvents )
	{
		mask |= 1UL << server->USBEvents->mp_SigBit;
	}

	task = FindTask( NULL );

	priority = SetTaskPri( task, AUDIO_WORKER_PRIORITY );

	result = RETURN_OK;

	Mix_ArmTimer( server );

	while ( ! ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) )
	{
		if ( CheckIO( & server->Timer.Request ) )
		{
			WaitIO( & server->Timer.Request );

			if ( server->Timer.Request.io_Error )
			{
				result = RETURN_FAIL;
				goto exit;
			}

			server->Tick++;

			Mix_ReadSpeaker( server );

			Mix_ArmTimer( server );
		}

		Mix_CollectIO( server );

		Mix_CollectDiscovery( server );

		if ( server->USBSubscription )
		{
			Mix_CollectUSBEvents( server );
		}

		Mix_DiscoverOutputs( server );

		Mix_Receive( server, TRUE );

		if ( server->Closing )
		{
			break;
		}

		for( index = 0; index < MIX_ENGINE_STREAMS; index++ )
		{
			stream = & server->Streams[index];

			if ( ( stream->Status.Token ) && ( ( server->Tick - stream->LastClient >= MIX_CLIENT_TIMEOUT ) ||
				  ( ( index == MIX_TEST_STREAM ) && ( ! stream->Status.Frames ) && ( ! stream->Status.InFlight ) ) ) )
			{
				Mix_ResetStream( server, index );
			}
		}

		for( index = 1; index <= MIX_OUTPUTS; index++ )
		{
			Mix_ServiceOutput( server, index );
		}

		Mix_UpdateWaiters( server );

		if ( Wait( mask ) & SIGBREAKF_CTRL_C )
		{
			break;
		}
	}

	if ( ! CheckIO( & server->Timer.Request ) )
	{
		AbortIO( & server->Timer.Request );
	}

	WaitIO( & server->Timer.Request );

exit:
	SetTaskPri( task, priority );

	return ( result );
}

// --

static BOOL
Mix_AddPort( struct MsgPort *port )
{
	BOOL added;

	port->mp_Node.ln_Name = MIX_PORT;

	Forbid();

	added = ! FindPort( MIX_PORT );

	if ( added )
	{
		AddPort( port );
	}

	Permit();

	return ( added );
}

// --

static U32
Mix_Instance( void )
{
	struct Library *base;
	struct UtilityIFace *utility;

	U32 epoch;

	epoch = 0;

	base = OpenLibrary( "utility.library", 50 );

	if ( base )
	{
		utility = (PTR) GetInterface( base, "main", 1, NULL );

		if ( utility )
		{
			epoch = utility->GetUniqueID();

			if ( ! epoch )
			{
				epoch = utility->GetUniqueID();
			}

			DropInterface( (PTR) utility );
		}

		CloseLibrary( base );
	}

	return ( epoch );
}

// --

static void
Mix_ShutdownOutputs( struct MixServer *server )
{
	struct MixOutput *output;

	U32 route;
	U32 mask;
	BOOL pending;

	mask = ( 1UL << server->ScanReplies->mp_SigBit ) | ( 1UL << server->IOReplies->mp_SigBit );

	for( route = 1; route <= MIX_OUTPUTS; route++ )
	{
		output = & server->Outputs[route - 1];

		if ( ( output->Status.State == MIX_READY ) || ( output->Status.State == MIX_STARTING ) )
		{
			Mix_RetireOutput( server, route, IOERR_ABORTED );
		}
	}

	do
	{
		Mix_CollectIO( server );

		Mix_CollectDiscovery( server );

		pending = ( server->Opening != 0 ) || ( server->Scanning );

		for( route = 1; route <= MIX_OUTPUTS; route++ )
		{
			output = & server->Outputs[route - 1];

			if ( output->Status.State == MIX_RETIRING )
			{
				Mix_ServiceOutput( server, route );
			}

			pending |= ( output->Status.State == MIX_RETIRING ) || ( output->Status.State == MIX_CLOSING );
		}

		if ( pending )
		{
			Wait( mask );
		}
	}
	while( pending );
}

// --

S32
Mix_Serve( const struct MixConfig *config )
{
	struct MixServer *server;
	struct MixOutputStatus *output;

	U32 index;
	S32 result;

	result = RETURN_FAIL;

	server = AllocVecTags( sizeof( *server ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	if ( ! server )
	{
		return ( result );
	}

	server->Epoch = Mix_Instance();

	if ( ! server->Epoch )
	{
		Printf( "Could not assign a mixer instance ID.\n" );
		goto bailout;
	}

	server->Port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	server->Replies = AllocSysObjectTags( ASOT_PORT, TAG_END );

	server->ScanReplies = AllocSysObjectTags( ASOT_PORT, TAG_END );

	server->IOReplies = AllocSysObjectTags( ASOT_PORT, TAG_END );

	server->IOExits = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ( ! server->Port ) || ( ! server->Replies ) || ( ! server->ScanReplies ) ||
		( ! server->IOReplies ) || ( ! server->IOExits ) || ( ! Mix_StartIO( server ) ) )
	{
		goto bailout;
	}

	server->Timer.Request.io_Message.mn_Length = sizeof( server->Timer );
	server->Timer.Request.io_Message.mn_ReplyPort = server->Replies;

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, & server->Timer.Request, 0 ) )
	{
		Printf( "Could not open mixer timer.\n" );
		goto bailout;
	}

	if ( ! Mix_AddPort( server->Port ) )
	{
		Printf( "A mixer test server is already running.\n" );

		CloseDevice( & server->Timer.Request );

		goto bailout;
	}

	server->Default = config->Default;
	server->Master = config->Master;
	server->PauseOnLoss = !! config->PauseOnLoss;
	server->Discover = !! config->Discover;
	server->LastScan = 0U - MIX_SCAN_TICKS;

	memcpy( server->Apps, config->Apps, sizeof( server->Apps ) );

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		server->Slots[index].Selected = config->Selected[index];
		server->Slots[index].Gain = config->Gain[index];
		server->Slots[index].Muted = !! ( config->Muted & ( 1U << index ) );

		Mix_ResetStream( server, index );
	}

	for( index = 0; index < MIX_OUTPUTS; index++ )
	{
		output = & server->Outputs[index].Status;
		server->Outputs[index].Discovered = !! ( config->AutoOutputs & ( 1U << index ) );
		server->Outputs[index].Level = config->OutputLevel[index];

		strcpy( output->ID, config->IDs[index] );

		if ( output->ID[0] )
		{
			Mix_BeginOpen( server, & server->Outputs[index] );
		}
	}

	Printf( "Mixer running. Use MIX STATUS to check the outputs, Ctrl-C to stop.\n" );

	Mix_StartUSBWatch( server );

	Mix_ReadSpeaker( server );

	result = Mix_RunServer( server );

	server->Closing = TRUE;

	RemPort( server->Port );

	Mix_Receive( server, FALSE );

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		Mix_ReplyWaiter( & server->Streams[index], MIX_SHUTDOWN );
	}

	Mix_StopUSBWatch( server );

	Mix_ShutdownOutputs( server );

	for( index = 0; index < MIX_OUTPUTS; index++ )
	{
		output = & server->Outputs[index].Status;

		if ( output->ID[0] )
		{
			Printf( "Output %lc: Batches with multiple streams: %lu. Short writes: %lu.\n",
				'A' + index, output->MixedBatches, output->ShortWrites );
		}
	}

	CloseDevice( & server->Timer.Request );

bailout:
	if ( server->IOExits )
	{
		Mix_StopIO( server );

		FreeSysObject( ASOT_PORT, server->IOExits );
	}

	if ( server->IOReplies )
	{
		FreeSysObject( ASOT_PORT, server->IOReplies );
	}

	if ( server->ScanReplies )
	{
		FreeSysObject( ASOT_PORT, server->ScanReplies );
	}

	if ( server->Replies )
	{
		FreeSysObject( ASOT_PORT, server->Replies );
	}

	if ( server->Port )
	{
		FreeSysObject( ASOT_PORT, server->Port );
	}

	FreeVec( server );

	return ( result );
}
