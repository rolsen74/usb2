
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Audio_ClockUsable( struct AudioUnit *unit, const struct AudioClockPath *clock )
{
	U8 value;

	if ( ! clock->Validity )
	{
		return ( TRUE );
	}

	return ( ( Audio_EntityControl( unit, clock->Interface, clock->Entity, 0x0200, 1, TRUE,
		&value, sizeof( value ) ) == sizeof( value ) ) && ( value == 1 ) );
}

// --

SEC_CODE void
Audio_ClockValidity( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioClockPath clock;

	U32 valid;
	U8 reply;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( valid ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( ( ! AUDIO_CLOCK_ENTITIES( unit ) ) || ( ! unit->Clock.Entity ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ! Audio_CurrentClockPath( unit, &clock ) )
	{
		ioreq->io_Error = AUDIO_ERR_CLOCK_QUERY;

		return;
	}

	if ( ! clock.Validity )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( Audio_EntityControl( unit, clock.Interface, clock.Entity, 0x0200, 1, TRUE,
		&reply, sizeof( reply ) ) != sizeof( reply ) ) || ( reply > 1 ) )
	{
		ioreq->io_Error = AUDIO_ERR_CLOCK_QUERY;

		return;
	}

	valid = reply;

	CopyMem( &valid, ioreq->io_Data, sizeof( valid ) );

	ioreq->io_Actual = sizeof( valid );
}

// --
