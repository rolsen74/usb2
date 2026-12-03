
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static void
ReplyEvent( struct AudioUnit *unit, S32 error )
{
	struct IOStdReq *ioreq;

	ioreq = unit->ClockWatch;

	if ( ! ioreq )
	{
		return;
	}

	unit->ClockWatch = NULL;

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		error = IOERR_ABORTED;
	}

	ioreq->io_Error = error;
	ioreq->io_Actual = 0;

	if ( ! error )
	{
		CopyMem( &unit->ClockEvent, ioreq->io_Data, sizeof( unit->ClockEvent ) );

		ioreq->io_Actual = sizeof( unit->ClockEvent );
	}

	ReplyMsg( (PTR) ioreq );
}

// --

SEC_CODE S32
Audio_ClockWatch( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	if ( ( ! AUDIO_CLOCK_ENTITIES( unit ) ) || ( ! unit->ClockPort ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return ( FALSE );
	}

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( unit->ClockEvent ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return ( FALSE );
	}

	if ( unit->ClockWatch )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return ( FALSE );
	}

	ObtainSemaphore( &unit->Base->Semaphore );

	unit->ClockWatch = ioreq;

	if ( ( ioreq->io_Flags & AUDIO_IO_ABORT ) ||
		( ( unit->ClockEvent.Generation ) && ( unit->ClockEvent.Generation != ioreq->io_Offset ) ) )
	{
		ReplyEvent( unit, 0 );
	}

	ReleaseSemaphore( &unit->Base->Semaphore );

	return ( TRUE );
}

// --

SEC_CODE void
Audio_ClockNotify( struct AudioUnit *unit, U32 state, U32 rate )
{
	if ( ( state == unit->ClockEvent.State ) && ( rate == unit->ClockEvent.SampleRate ) )
	{
		return;
	}

	ObtainSemaphore( &unit->Base->Semaphore );

	unit->ClockEvent.Generation++;

	if ( ! unit->ClockEvent.Generation )
	{
		unit->ClockEvent.Generation = 1;
	}

	unit->ClockEvent.State = state;
	unit->ClockEvent.SampleRate = rate;

	ReplyEvent( unit, 0 );

	ReleaseSemaphore( &unit->Base->Semaphore );
}

// --

SEC_CODE void
Audio_ClockWatchStop( struct AudioUnit *unit, S32 error )
{
	ObtainSemaphore( &unit->Base->Semaphore );

	ReplyEvent( unit, error );

	ReleaseSemaphore( &unit->Base->Semaphore );
}

// --
