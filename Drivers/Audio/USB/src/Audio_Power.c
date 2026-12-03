
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <devices/timer.h>

// --

SEC_CODE S32
Audio_WakeDomain( struct AudioUnit *unit, U8 interface, U16 entity, U16 selector, const U8 *delays, U32 maxState )
{
	struct MsgPort *port;
	struct TimeRequest *timer;

	U32 delay;
	U8 state;
	U8 active;
	S32 ready;

	active = 0;
	ready = FALSE;

	ObtainSemaphore( &unit->Base->ControlSemaphore );

	if ( ( Audio_EntityControl( unit, interface, entity, selector, 1, TRUE, &state, 1 ) != 1 ) || ( state > maxState ) )
	{
		goto bailout;
	}

	if ( ! state )
	{
		ready = TRUE;

		goto bailout;
	}

	delays += ( state - 1 ) * 2;
	delay = ( delays[0] | ( (U16) delays[1] << 8 ) ) * 50U;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto bailout;
	}

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ), ASOIOR_ReplyPort, port, TAG_END );

	if ( timer )
	{
		if ( ! OpenDevice( TIMERNAME, UNIT_MICROHZ, (PTR) timer, 0 ) )
		{
			if ( Audio_EntityControl( unit, interface, entity, selector, 1, FALSE, &active, 1 ) == 1 )
			{
				timer->Request.io_Command = TR_ADDREQUEST;
				timer->Time.Seconds = delay / 1000000U;
				timer->Time.Microseconds = delay % 1000000U;

				ready = ( DoIO( (PTR) timer ) == 0 );
			}

			CloseDevice( (PTR) timer );
		}

		FreeSysObject( ASOT_IOREQUEST, timer );
	}

	FreeSysObject( ASOT_PORT, port );

bailout:
	ReleaseSemaphore( &unit->Base->ControlSemaphore );

	return ( ready );
}

// --
