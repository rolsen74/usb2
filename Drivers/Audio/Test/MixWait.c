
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

void
Mix_StartWait( struct MixServer *server, struct MixStream *stream, struct MixMessage *message )
{
	if ( ( ! message->Value ) || ( message->Value & ~MIX_WAIT_MASK ) )
	{
		message->Result = MIX_INVALID;

		return;
	}

	if ( stream->Waiter )
	{
		message->Result = MIX_BUSY;

		return;
	}

	stream->Waiter = message;
	stream->WaitStarted = server->Tick;
	message->Result = MIX_DEFERRED;
}

// --

void
Mix_ReplyWaiter( struct MixStream *stream, S32 result )
{
	struct MixMessage *message;

	message = stream->Waiter;

	if ( message )
	{
		stream->Waiter = NULL;
		message->Result = result;

		ReplyMsg( & message->Message );
	}
}

// --

static void
Mix_UpdateWaiter( const struct MixServer *server, struct MixStream *stream )
{
	struct MixMessage *message;
	struct USB2MixerRoute route;

	U32 interests;
	U32 writable;
	U32 changes;

	message = stream->Waiter;
	interests = message->Value;
	changes = 0;
	writable = 0;

	if ( ( interests & USB2_MIXER_WAIT_WRITABLE ) && ( stream->State == MIX_STREAM_PLAYING ) &&
		( Mix_ActiveRoute( server, stream ) ) )
	{
		writable = Mix_FreeFrames( stream );

		if ( writable )
		{
			changes |= USB2_MIXER_WAIT_WRITABLE;
		}
	}

	if ( interests & USB2_MIXER_WAIT_ROUTE )
	{
		Mix_GetStreamRoute( server, stream, & route );

		if ( ( strncmp( message->Data.Route.Selected, route.Selected, sizeof( route.Selected ) ) ) ||
			( strncmp( message->Data.Route.Active, route.Active, sizeof( route.Active ) ) ) )
		{
			changes |= USB2_MIXER_WAIT_ROUTE;
		}
	}

	if ( ( interests & USB2_MIXER_WAIT_DRAIN ) && ( stream->State != MIX_STREAM_PLAYING ) &&
		( ! stream->Status.Frames ) && ( ! stream->Status.InFlight ) )
	{
		changes |= USB2_MIXER_WAIT_DRAIN;
	}

	if ( ( changes ) || ( server->Tick != stream->WaitStarted ) )
	{
		message->Value = changes;
		message->Accepted = writable;

		if ( interests & USB2_MIXER_WAIT_ROUTE )
		{
			message->Data.Route = route;
		}

		Mix_ReplyWaiter( stream, MIX_OK );
	}
}

// --

void
Mix_UpdateWaiters( struct MixServer *server )
{
	struct MixStream *stream;

	U32 index;

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		stream = & server->Streams[index];

		if ( stream->Waiter )
		{
			Mix_UpdateWaiter( server, stream );
		}
	}
}

// --
