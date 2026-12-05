
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include <proto/dos.h>
#include <time.h>

// --

S32
Legacy_AMPAttached( struct USB2_Register *reg, S32 *detached )
{
	struct USB2_NotifyMessage *message;

	while ( ( message = (PTR) GetMsg( reg->Stack_MsgPort ) ) )
	{
		if ( message->nm_Command == USBNC_Detached )
		{
			*detached = TRUE;
		}

		ReplyMsg( (PTR) message );
	}

	return ( ! *detached );
}

// --

U64
Legacy_AMPNow( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000U + time.tv_nsec / 1000U );
}

// --

S32
Legacy_AMPReadEvent( struct USB2_Register *reg, struct USB2_EPResource *resource,
	U8 *event, U64 deadline, S32 *detached, S32 *interrupted, S32 *desynced )
{
	struct USB2_IORequest *io;

	U64 now;
	U32 actual;
	U32 used;
	U32 expected;
	U32 mask;
	U32 signals;
	S32 error;
	S32 cancelled;

	*interrupted = FALSE;

	if ( ( *desynced ) || ( ! resource->EndPointMax ) )
	{
		return ( -1 );
	}

	io = resource->IORequests[0];
	mask = resource->MsgPortBit | reg->Stack_MsgPortBit | SIGBREAKF_CTRL_C;
	used = 0;
	expected = 0;

	for ( ;; )
	{
		if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) || ( ! Legacy_AMPAttached( reg, detached ) ) )
		{
			*desynced = used != 0;

			return ( -1 );
		}

		now = Legacy_AMPNow();

		if ( ( ! now ) || ( now >= deadline ) )
		{
			*desynced = used != 0;

			fputs( "Timed out waiting for an AMP HCI event.\n", stderr );

			return ( -1 );
		}

		io->io_Command = CMD_READ;
		io->io_Data = event + used;
		io->io_Length = MIN( resource->EndPointMax, AMP_EVENT_SIZE - used );
		io->io_Actual = 0;
		io->io_TimeOut = MIN( LEGACY_TIMEOUT, deadline - now );
		io->io_AllowShortPackets = TRUE;
		cancelled = FALSE;

		SendIO( (PTR) io );

		while ( ! CheckIO( (PTR) io ) )
		{
			signals = Wait( mask );

			cancelled = ( signals & SIGBREAKF_CTRL_C ) || ( ! Legacy_AMPAttached( reg, detached ) );

			if ( cancelled )
			{
				if ( ! CheckIO( (PTR) io ) )
				{
					AbortIO( (PTR) io );
				}

				break;
			}
		}

		error = WaitIO( (PTR) io );

		io->io_Data = NULL;
		actual = io->io_Actual;

		if ( error == USB2Err_Device_Detached )
		{
			*detached = TRUE;
		}

		Legacy_AMPAttached( reg, detached );

		if ( ( error == USB2Err_Host_Stall ) && ( ! *detached ) )
		{
			USB2_EPRes_Destall( resource );
		}

		cancelled |= CheckSignal( SIGBREAKF_CTRL_C ) != 0;

		if ( *detached )
		{
			return ( -1 );
		}

		if ( ! error )
		{
			now = Legacy_AMPNow();
			*interrupted = ( cancelled ) || ( ! now ) || ( now >= deadline );

			if ( actual > io->io_Length )
			{
				*desynced = TRUE;

				return ( -1 );
			}

			used += actual;

			if ( ( ! expected ) && ( used >= 2 ) )
			{
				expected = 2U + event[1];
			}

			if ( ( expected ) && ( used >= expected ) )
			{
				break;
			}

			if ( *interrupted )
			{
				*desynced = used != 0;

				return ( -1 );
			}

			// An idle ZLP can follow a previously completed event.
			if ( ( used ) && ( actual < resource->EndPointMax ) )
			{
				fputs( "Truncated AMP HCI event.\n", stderr );

				return ( -1 );
			}
		}
		else if ( ( cancelled ) || ( error != USB2Err_Host_Timeout ) || ( actual ) || ( used ) )
		{
			*desynced = ( used ) || ( actual );

			fprintf( stderr, "AMP event read failed (USB error %ld).\n", (long) error );

			return ( -1 );
		}
	}

	if ( ( used != expected ) ||
		( ( event[0] == 0x0e ) && ( used < 5 ) ) ||
		( ( event[0] == 0x0f ) && ( used != 6 ) ) )
	{
		*desynced = used != expected;

		fputs( "Malformed AMP HCI event.\n", stderr );

		return ( -1 );
	}

	return ( used );
}

// --
