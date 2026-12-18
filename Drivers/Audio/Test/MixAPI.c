
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <string.h>
#include "MixTest.h"

// --

struct USB2Mixer
{
	struct MixExtendedMessage Request;
	struct MixMessage *Watch;

	char PendingID[AUDIO_ENDPOINT_ID_SIZE];
	U32 RouteRevision;
	U32 WatchInterests;
	U32 WriteFrames;
};

// --

static BOOL
Mix_Post( struct MixMessage *message )
{
	struct MsgPort *port;

	Forbid();

	port = FindPort( MIX_PORT );

	if ( port )
	{
		PutMsg( port, & message->Message );
	}

	Permit();

	return ( port != NULL );
}

// --

S32
Mix_RequestService( const struct AudioMixerStart *options )
{
	struct MsgPort *port;
	struct IOStdReq request;
	struct Task *task;

	S32 error;

	task = FindTask( NULL );

	if ( task->tc_Node.ln_Type != NT_PROCESS )
	{
		return ( IOERR_OPENFAIL );
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( IOERR_OPENFAIL );
	}

	request = (struct IOStdReq) { 0 };
	request.io_Message.mn_Length = sizeof( request );
	request.io_Message.mn_ReplyPort = port;

	error = OpenDevice( AUDIO_DEVICE_NAME, USB2_MEDIA_QUERY_UNIT, (PTR) &request, 0 );

	if ( ! error )
	{
		request.io_Command = AUDIO_CMD_START_MIXER;
		request.io_Data = (PTR) options;
		request.io_Length = options ? sizeof( *options ) : 0;

		error = DoIO( (PTR) &request );

		CloseDevice( (PTR) &request );
	}

	FreeSysObject( ASOT_PORT, port );

	return ( error );
}

// --

static BOOL
Mix_ServiceReady( void )
{
	BOOL ready;

	Forbid();

	ready = FindPort( MIX_PORT ) != NULL;

	Permit();

	return ( ready );
}

// --

BOOL
Mix_EnsureService( const struct AudioMixerStart *options )
{
	U32 attempt;

	if ( ( ! options ) && ( Mix_ServiceReady() ) )
	{
		return ( TRUE );
	}

	if ( Mix_RequestService( options ) )
	{
		return ( FALSE );
	}

	for ( attempt = 0; attempt < 250; attempt++ )
	{
		if ( Mix_ServiceReady() )
		{
			return ( TRUE );
		}

		if ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C )
		{
			break;
		}

		Delay( 1 );
	}

	return ( FALSE );
}

// --

BOOL
Mix_Exchange( struct MixMessage *message )
{
	if ( ! Mix_Post( message ) )
	{
		if ( ( message->Operation != MIX_START ) || ( ! Mix_EnsureService( NULL ) ) || ( ! Mix_Post( message ) ) )
		{
			return ( FALSE );
		}
	}

	WaitPort( message->Message.mn_ReplyPort );

	GetMsg( message->Message.mn_ReplyPort );

	return ( TRUE );
}

// --

BOOL
Mix_ExchangeSamples( struct MixExtendedMessage *request, const S16 *samples, U32 frames )
{
	struct MixMessage *message;

	U32 first;
	BOOL replied;

	message = & request->Message;
	message->Operation = MIX_SAMPLES;
	// An older service can reply without decoding an extended request after a restart.
	message->Result = MIX_STALE;
	message->Frames = frames;
	first = MIN( frames, MIX_MESSAGE_FRAMES );

	memcpy( message->Data.Samples, samples, first * MIX_FRAME_BYTES );

	if ( first < frames )
	{
		memcpy( request->Samples, samples + first * MIX_CHANNELS, ( frames - first ) * MIX_FRAME_BYTES );

		message->Message.mn_Length = sizeof( *request );
	}

	replied = Mix_Exchange( message );

	message->Message.mn_Length = sizeof( *message );

	return ( replied );
}

// --

BOOL
Mix_StatusExchange( struct MixMessage *message )
{
	message->Operation = MIX_STATUS_ALL;

	memset( message->Data.Status.OutputProgress, 0, sizeof( message->Data.Status.OutputProgress ) );
	message->Data.Status.ControlsVersion = 0;
	message->Data.Status.MasterMuted = FALSE;
	message->Data.Status.MeterVersion = 0;

	if ( ! Mix_Exchange( message ) )
	{
		return ( FALSE );
	}

	if ( ( message->Result == MIX_INVALID ) || ( message->Result == MIX_STALE ) )
	{
		// The older service only fills the original two-output status fields.
		memset( message->Data.Status.ExtraOutputs, 0, sizeof( message->Data.Status.ExtraOutputs ) );

		message->Operation = MIX_STATUS;

		return ( Mix_Exchange( message ) );
	}

	return ( TRUE );
}

// --

static S32
Mix_Call( struct USB2Mixer *client, U32 operation )
{
	struct MixMessage *message;

	message = & client->Request.Message;
	message->Operation = operation;
	message->Result = MIX_STALE;

	if ( ! Mix_Exchange( message ) )
	{
		return ( USB2_MIXER_NO_SERVER );
	}

	return ( message->Result );
}

// --

static struct USB2Mixer *
Mix_NewClient( void )
{
	struct USB2Mixer *handle;
	struct MsgPort *reply;

	handle = AllocVecTags( sizeof( *handle ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	if ( ! handle )
	{
		return ( NULL );
	}

	reply = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		FreeVec( handle );

		return ( NULL );
	}

	handle->Request.Message.Message.mn_Length = sizeof( handle->Request.Message );
	handle->Request.Message.Message.mn_ReplyPort = reply;

	return ( handle );
}

// --

static void
Mix_FreeClient( struct USB2Mixer *client )
{
	if ( client->Watch )
	{
		if ( client->WatchInterests )
		{
			WaitPort( client->Watch->Message.mn_ReplyPort );

			GetMsg( client->Watch->Message.mn_ReplyPort );
		}

		FreeSysObject( ASOT_PORT, client->Watch->Message.mn_ReplyPort );

		FreeVec( client->Watch );
	}

	FreeSysObject( ASOT_PORT, client->Request.Message.Message.mn_ReplyPort );

	FreeVec( client );
}

// --

static U32
Mix_OutputState( const struct MixOutputStatus *output )
{
	switch( output->State )
	{
		case MIX_READY: return ( USB2_MIXER_OUTPUT_READY );
		case MIX_IDLE: return ( USB2_MIXER_OUTPUT_IDLE );
		case MIX_OPENING:
		case MIX_STARTING: return ( USB2_MIXER_OUTPUT_CHECKING );
		default: return ( output->Error == IOERR_UNITBUSY ? USB2_MIXER_OUTPUT_BUSY : USB2_MIXER_OUTPUT_UNAVAILABLE );
	}
}

// --

S32
USB2Mixer_ListOutputs( struct USB2MixerOutput *outputs, U32 capacity, U32 *count )
{
	struct USB2Mixer *handle;
	const struct MixOutputStatus *source;
	struct USB2MixerOutput *dest;

	U32 index;
	S32 result;

	if ( ( ! count ) || ( ( capacity ) && ( ! outputs ) ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	*count = 0;

	handle = Mix_NewClient();

	if ( ! handle )
	{
		return ( USB2_MIXER_NO_MEMORY );
	}

	result = ( Mix_EnsureService( NULL ) && Mix_StatusExchange( & handle->Request.Message ) ) ?
		handle->Request.Message.Result : USB2_MIXER_NO_SERVER;

	if ( result == USB2_MIXER_OK )
	{
		for( index = 0; index < MIX_OUTPUTS; index++ )
		{
			source = Mix_StatusOutput( & handle->Request.Message.Data.Status, index );

			if ( ! source->ID[0] )
			{
				continue;
			}

			if ( *count < capacity )
			{
				dest = & outputs[*count];

				memcpy( dest->ID, source->ID, sizeof( dest->ID ) );

				memcpy( dest->Name, source->Name, sizeof( dest->Name ) );

				dest->Rate = source->Rate;
				dest->Bits = source->Bits;

				dest->State = Mix_OutputState( source );
			}

			++*count;
		}
	}

	Mix_FreeClient( handle );

	return ( result );
}

// --

S32
USB2Mixer_Open( struct USB2Mixer **client, const char *appID, const char *name, U32 rate )
{
	struct USB2Mixer *handle;

	S32 result;

	if ( ! client )
	{
		return ( USB2_MIXER_INVALID );
	}

	*client = NULL;

	if ( ( ! appID ) || ( ! appID[0] ) || ( strlen( appID ) >= USB2_MIXER_APP_ID_SIZE ) ||
		( ! name ) || ( ! name[0] ) || ( strlen( name ) >= USB2_MIXER_NAME_SIZE ) ||
		( rate < MIX_MIN_RATE ) || ( rate > MIX_MAX_RATE ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	handle = Mix_NewClient();

	if ( ! handle )
	{
		return ( USB2_MIXER_NO_MEMORY );
	}

	handle->Request.Message.Stream = MIX_ANY_STREAM;
	handle->Request.Message.Rate = rate;

	strcpy( handle->Request.Message.Data.Client.AppID, appID );

	strcpy( handle->Request.Message.Data.Client.Name, name );

	result = Mix_Call( handle, MIX_START );

	if ( result == USB2_MIXER_OK )
	{
		handle->WriteFrames = ( handle->Request.Message.Value == MIX_EXTENDED_FRAMES ) ?
			MIX_EXTENDED_FRAMES : MIX_MESSAGE_FRAMES;
		*client = handle;
	}
	else
	{
		Mix_FreeClient( handle );
	}

	return ( result );
}

// --

S32
USB2Mixer_Queue( struct USB2Mixer *client, const S16 *samples, U32 frames, U32 *accepted )
{
	struct MixMessage *message;

	if ( ! accepted )
	{
		return ( USB2_MIXER_INVALID );
	}

	*accepted = 0;

	if ( ( ! client ) || ( ! samples ) || ( ! frames ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	if ( ! Mix_ExchangeSamples( & client->Request, samples, MIN( frames, client->WriteFrames ) ) )
	{
		return ( USB2_MIXER_NO_SERVER );
	}

	message = & client->Request.Message;

	if ( message->Result == MIX_OK )
	{
		*accepted = message->Accepted;
	}

	return ( message->Result );
}

// --

S32
USB2Mixer_SelectOutput( struct USB2Mixer *client, const char *id )
{
	const char *selected;
	S32 result;

	if ( ( ! client ) || ( ( id ) && ( ( ! id[0] ) || ( strlen( id ) >= AUDIO_ENDPOINT_ID_SIZE ) ) ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	selected = id ? id : "";
	client->Request.Message.Revision = 0;

	if ( ( client->RouteRevision ) && ( ! strcmp( selected, client->PendingID ) ) )
	{
		client->Request.Message.Revision = client->RouteRevision;
	}

	strcpy( client->Request.Message.Data.ID, selected );

	result = Mix_Call( client, MIX_CLIENT_ROUTE );

	client->RouteRevision = ( result == USB2_MIXER_RETRY ) ? client->Request.Message.Revision : 0;

	if ( client->RouteRevision )
	{
		strcpy( client->PendingID, selected );
	}

	return ( result );
}

// --

S32
USB2Mixer_GetRoute( struct USB2Mixer *client, struct USB2MixerRoute *route )
{
	S32 result;

	if ( ( ! client ) || ( ! route ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	result = Mix_Call( client, MIX_CLIENT_STATUS );

	if ( result == USB2_MIXER_OK )
	{
		*route = client->Request.Message.Data.Route;
	}

	return ( result );
}

// --

S32
USB2Mixer_GetProgress( struct USB2Mixer *client, struct USB2MixerProgress *progress )
{
	S32 result;

	if ( ( ! client ) || ( ! progress ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	result = Mix_Call( client, MIX_CLIENT_PROGRESS );

	if ( result == USB2_MIXER_OK )
	{
		*progress = client->Request.Message.Data.Progress;
	}

	return ( result );
}

// --

static void
Mix_CopyEvent( const struct MixMessage *message, U32 interests, struct USB2MixerEvent *event )
{
	event->Changes = message->Value;
	event->Writable = message->Accepted;

	if ( interests & USB2_MIXER_WAIT_ROUTE )
	{
		event->Route = message->Data.Route;
	}
}

// --

static void
Mix_WatchRoute( struct MixMessage *message, U32 interests, const struct USB2MixerRoute *previous )
{
	if ( interests & USB2_MIXER_WAIT_ROUTE )
	{
		if ( previous )
		{
			message->Data.Route = *previous;
		}
		else
		{
			memset( & message->Data.Route, 0, sizeof( message->Data.Route ) );
		}
	}
}

// --

S32
USB2Mixer_Wait( struct USB2Mixer *client, U32 interests, struct USB2MixerEvent *event )
{
	S32 result;

	if ( ( ! client ) || ( ! event ) || ( ! interests ) || ( interests & ~MIX_WAIT_MASK ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	if ( client->WatchInterests )
	{
		return ( USB2_MIXER_BUSY );
	}

	client->Request.Message.Value = interests;

	Mix_WatchRoute( & client->Request.Message, interests, & event->Route );

	result = Mix_Call( client, MIX_CLIENT_WAIT );

	if ( result == USB2_MIXER_OK )
	{
		Mix_CopyEvent( & client->Request.Message, interests, event );
	}

	return ( result );
}

// --

static BOOL
Mix_AllocWatch( struct USB2Mixer *client )
{
	struct MixMessage *watch;
	struct MsgPort *replies;

	watch = AllocVecTags( sizeof( *watch ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	if ( ! watch )
	{
		return ( FALSE );
	}

	replies = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! replies )
	{
		FreeVec( watch );

		return ( FALSE );
	}

	watch->Message.mn_ReplyPort = replies;
	watch->Message.mn_Length = sizeof( *watch );
	watch->Operation = MIX_CLIENT_WAIT;
	client->Watch = watch;

	return ( TRUE );
}

// --

S32
USB2Mixer_BeginWait( struct USB2Mixer *client, U32 interests, const struct USB2MixerRoute *previous )
{
	struct MixMessage *watch;

	if ( ( ! client ) || ( ! interests ) || ( interests & ~MIX_WAIT_MASK ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	if ( client->WatchInterests )
	{
		return ( USB2_MIXER_BUSY );
	}

	if ( ( ! client->Watch ) && ( ! Mix_AllocWatch( client ) ) )
	{
		return ( USB2_MIXER_NO_MEMORY );
	}

	watch = client->Watch;
	watch->Stream = client->Request.Message.Stream;
	watch->Token = client->Request.Message.Token;
	watch->Epoch = client->Request.Message.Epoch;
	watch->Value = interests;

	Mix_WatchRoute( watch, interests, previous );

	if ( ! Mix_Post( watch ) )
	{
		return ( USB2_MIXER_NO_SERVER );
	}

	client->WatchInterests = interests;

	return ( USB2_MIXER_OK );
}

// --

U32
USB2Mixer_WaitMask( const struct USB2Mixer *client )
{
	return ( ( ( client ) && ( client->WatchInterests ) ) ? ( 1UL << client->Watch->Message.mn_ReplyPort->mp_SigBit ) : 0 );
}

// --

S32
USB2Mixer_FinishWait( struct USB2Mixer *client, struct USB2MixerEvent *event )
{
	struct MixMessage *watch;

	if ( ( ! client ) || ( ! event ) || ( ! client->WatchInterests ) )
	{
		return ( USB2_MIXER_INVALID );
	}

	watch = client->Watch;

	if ( ! GetMsg( watch->Message.mn_ReplyPort ) )
	{
		return ( USB2_MIXER_RETRY );
	}

	if ( watch->Result == USB2_MIXER_OK )
	{
		Mix_CopyEvent( watch, client->WatchInterests, event );
	}

	client->WatchInterests = 0;

	return ( watch->Result );
}

// --

S32
USB2Mixer_Drain( struct USB2Mixer *client )
{
	return ( client ? Mix_Call( client, MIX_DRAIN ) : USB2_MIXER_INVALID );
}

// --

S32
USB2Mixer_Flush( struct USB2Mixer *client )
{
	return ( client ? Mix_Call( client, MIX_FLUSH ) : USB2_MIXER_INVALID );
}

// --

void
USB2Mixer_Close( struct USB2Mixer *client )
{
	if ( client )
	{
		Mix_Call( client, MIX_STOP );

		Mix_FreeClient( client );
	}
}
