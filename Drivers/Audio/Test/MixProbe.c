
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

struct MixProbe
{
	struct MixOutput Output;
	struct MixOutputOpen Prepared;
};

// --

static BOOL
Mix_ProbeExclusive( const struct MixOutput *output, struct MsgPort *replies )
{
	struct AudioEndpointRequest second;

	S32 error;

	second = (struct AudioEndpointRequest) { 0 };
	second.IO.io_Message.mn_Length = sizeof( second );
	second.IO.io_Message.mn_ReplyPort = replies;
	second.Version = AUDIO_ENDPOINT_VERSION;
	second.Direction = AUDIO_ENDPOINT_OUTPUT;

	strcpy( second.ID, output->Status.ID );

	error = OpenDevice( AUDIO_DEVICE_NAME, AUDIO_UNIT_ENDPOINT, (PTR) & second.IO, AUDIO_OPEN_NATIVE_PCM );

	if ( ! error )
	{
		CloseDevice( (PTR) & second.IO );
	}

	if ( error != IOERR_UNITBUSY )
	{
		Printf( "Expected exclusive ownership, second open returned %ld.\n", error );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static BOOL
Mix_ProbeReply( struct MixOutput *output, const struct Message *reply )
{
	struct MixWrite *write;

	U32 slot;

	for( slot = 0; slot < output->Depth; slot++ )
	{
		write = & output->Writes[slot];

		if ( ( write->Active ) && ( reply == & write->Request.IO.io_Message ) )
		{
			write->Active = FALSE;

			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static BOOL
Mix_ProbeWrites( struct MixOutput *output, struct MsgPort *replies, struct MsgPort *ticks )
{
	struct TimeRequest timer;
	struct IOStdReq *io;
	struct MixWrite *write;
	struct Message *reply;

	U32 mask;
	U32 signals;
	U32 index;
	U32 length;
	U32 pending;
	BOOL ordered;
	BOOL success;

	timer = (struct TimeRequest) { 0 };
	timer.Request.io_Message.mn_Length = sizeof( timer );
	timer.Request.io_Message.mn_ReplyPort = ticks;

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, & timer.Request, 0 ) )
	{
		Printf( "Could not open the probe timer.\n" );

		return ( FALSE );
	}

	length = output->BatchSamples / 1000000U * MIX_CHANNELS * output->SampleBytes;
	mask = ( 1UL << replies->mp_SigBit ) | ( 1UL << ticks->mp_SigBit ) | SIGBREAKF_CTRL_C;
	ordered = TRUE;
	success = TRUE;
	pending = output->Depth;
	timer.Request.io_Command = TR_ADDREQUEST;
	timer.Time.Seconds = 4;

	SendIO( & timer.Request );

	for( index = 0; index < output->Depth; index++ )
	{
		write = & output->Writes[index];
		io = & write->Request.IO;
		io->io_Command = output->Depth > 1 ? AUDIO_CMD_QUEUE_WRITE : CMD_WRITE;
		io->io_Data = write->PCM;
		io->io_Length = length;
		io->io_Actual = 0;
		io->io_Error = 0;
		io->io_Offset = 0;
		write->Active = TRUE;

		SendIO( (PTR) io );
	}

	for( index = 0; index < output->Depth; index++ )
	{
		reply = GetMsg( replies );

		while ( ( ! reply ) && ( ! CheckIO( & timer.Request ) ) )
		{
			signals = Wait( mask );

			if ( signals & SIGBREAKF_CTRL_C )
			{
				break;
			}

			reply = GetMsg( replies );
		}

		if ( ! reply )
		{
			Printf( "Silent playback timed out or was interrupted.\n" );

			success = FALSE;
			break;
		}

		io = (PTR) reply;
		ordered &= io == & output->Writes[index].Request.IO;

		pending -= Mix_ProbeReply( output, reply );

		if ( ( io->io_Error ) || ( io->io_Actual != length ) )
		{
			Printf( "Silent playback returned %lu of %lu bytes (error %ld).\n", io->io_Actual, length, (S32) io->io_Error );

			success = FALSE;
		}
	}

	for( index = 0; index < output->Depth; index++ )
	{
		write = & output->Writes[index];

		if ( write->Active )
		{
			AbortIO( (PTR) & write->Request.IO );
		}
	}

	while( pending )
	{
		WaitPort( replies );

		reply = GetMsg( replies );

		if ( reply )
		{
			pending -= Mix_ProbeReply( output, reply );
		}
	}

	if ( ! CheckIO( & timer.Request ) )
	{
		AbortIO( & timer.Request );
	}

	WaitIO( & timer.Request );

	CloseDevice( & timer.Request );

	if ( ! ordered )
	{
		Printf( "Playback replies arrived out of submission order.\n" );
	}

	return ( ( success ) && ( ordered ) );
}

// --

S32
Mix_CheckOutput( const char *id )
{
	struct MixProbe *probe;
	struct MixOutput *output;
	struct MsgPort *replies;
	struct MsgPort *ticks;

	BOOL success;
	S32 error;
	S32 result;

	if ( ( ! id[0] ) || ( strlen( id ) >= AUDIO_ENDPOINT_ID_SIZE ) )
	{
		return ( RETURN_FAIL );
	}

	probe = AllocVecTags( sizeof( *probe ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	if ( ! probe )
	{
		return ( RETURN_FAIL );
	}

	output = & probe->Output;

	replies = AllocSysObjectTags( ASOT_PORT, TAG_END );

	ticks = AllocSysObjectTags( ASOT_PORT, TAG_END );

	result = RETURN_FAIL;

	if ( ( ! replies ) || ( ! ticks ) )
	{
		goto bailout;
	}

	error = Mix_OpenOutput( replies, & probe->Prepared, id );

	if ( error )
	{
		Printf( "Could not probe %s (error %ld).\n", id, error );

		goto bailout;
	}

	strcpy( output->Status.ID, id );

	Mix_AdoptOutput( output, & probe->Prepared );

	Printf( "Checking %s at %lu Hz, %lu-bit PCM, %lu write slots.\n",
		output->Status.Name, output->Status.Rate, output->Status.Bits, output->Depth );

	success = ( Mix_ProbeExclusive( output, replies ) ) && ( Mix_ProbeWrites( output, replies, ticks ) );

	CloseDevice( (PTR) & output->Request.IO );

	if ( success )
	{
		error = Mix_OpenOutput( replies, & probe->Prepared, id );

		if ( ! error )
		{
			CloseDevice( (PTR) & probe->Prepared.Request.IO );

			Printf( "Passed exclusive open, ordered silent playback and reopen.\n" );

			result = RETURN_OK;
		}
		else
		{
			Printf( "Could not reopen the checked output (error %ld).\n", error );
		}
	}

bailout:
	if ( ticks )
	{
		FreeSysObject( ASOT_PORT, ticks );
	}

	if ( replies )
	{
		FreeSysObject( ASOT_PORT, replies );
	}

	FreeVec( probe );

	return ( result );
}
