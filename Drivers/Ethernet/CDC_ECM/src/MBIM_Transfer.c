
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

#include <devices/timer.h>

// --

U64
MBIM_Now( void )
{
	struct TimeVal time;

	ITimer->GetUpTime( &time );

	return ( (U64) time.Seconds * 1000000U + time.Microseconds );
}

// --

U32
MBIM_Remaining( U64 start, U32 limit )
{
	U64 elapsed;

	elapsed = MBIM_Now() - start;

	return ( elapsed < limit ? limit - elapsed : 0 );
}

// --

static S32
ReadFragment( struct devUnit *unit, U8 *fragment, U32 timeout, U32 *length )
{
	S32 error;

	*length = 0;

	error = MBIM_Control( unit, fragment, unit->unit_MBIMControlSize, TRUE, MIN( timeout, 1000000U ) );

	if ( ( ! unit->unit_USBControlIOReq->io_Error ) || ( error == USB2Err_Host_Stall ) )
	{
		// If a retried GET stalls, the earlier attempt may already have consumed the response.
		unit->unit_MBIMPendingResponses--;
	}

	if ( ( ! unit->unit_USBControlIOReq->io_Error ) &&
		( unit->unit_USBControlIOReq->io_Actual <= unit->unit_MBIMControlSize ) )
	{
		*length = unit->unit_USBControlIOReq->io_Actual;
	}

	return ( error );
}

// --

static void
ReadIndication( struct devUnit *unit, const U8 *fragment, U32 length )
{
	struct MBIMFragmentState *state;

	U64 now;
	S32 result;

	if ( ( length < MBIM_FRAGMENT_HEADER ) || ( CDC_Get32( fragment ) != MBIM_INDICATE ) ||
		( CDC_Get32( fragment + 8 ) ) )
	{
		return;
	}

	state = &unit->unit_MBIMIndicationState;

	now = MBIM_Now();

	if ( ( ! CDC_Get32( fragment + 16 ) ) || ( now - unit->unit_MBIMIndicationTime >= MBIM_FRAGMENT_TIMEOUT ) )
	{
		state->Next = 0;
	}

	result = MBIM_Assemble( state, unit->unit_MBIMIndication, sizeof( unit->unit_MBIMIndication ),
		fragment, length, unit->unit_MBIMControlSize, MBIM_INDICATE_HEADER );

	unit->unit_MBIMIndicationTime = now;

	if ( result )
	{
		state->Next = 0;

		if ( result > 0 )
		{
			MBIM_HandleIndication( unit, unit->unit_MBIMIndication, result );
		}
	}
}

// --

static S32
DrainPending( struct devUnit *unit, U64 start, U32 timeout )
{
	U8 *fragment;
	U32 length;
	U32 remaining;
	S32 error;

	fragment = unit->unit_MBIMReply + MBIM_LOGICAL_BUFFER;

	while( unit->unit_MBIMPendingResponses )
	{
		remaining = MBIM_Remaining( start, timeout );

		if ( ! remaining )
		{
			return ( FALSE );
		}

		remaining = MBIM_RecoveryReadBudget( unit, remaining );
		remaining = MBIM_StreamReadBudget( unit, remaining );

		error = ReadFragment( unit, fragment, remaining, &length );

		ReadIndication( unit, fragment, length );

		MBIM_RecoveryResponse( unit, fragment, length );

		MBIM_StreamResponse( unit, fragment, length );

		// Commit stream state before dispatching a later modem indication.
		if ( ( unit->unit_MBIMStreamControl ) && ( unit->unit_MBIMStreamExchange.ReplyLength ) )
		{
			return ( TRUE );
		}

		if ( ( error ) && ( error != USB2Err_Host_Stall ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

void
MBIM_DrainPending( struct devUnit *unit )
{
	U64 start;

	if ( ! unit->unit_MBIMPendingResponses )
	{
		return;
	}

	start = MBIM_Now();

	DrainPending( unit, start, 1000000U );
}

// --

void
MBIM_Status( struct devUnit *unit )
{
	unit->unit_MBIMPendingResponses++;

	MBIM_DrainPending( unit );
}

// --

void
MBIM_SendHostError( struct devUnit *unit, U32 transaction, U32 error )
{
	U8 message[16];

	CDC_Put32( message, MBIM_HOST_ERROR );

	CDC_Put32( message + 4, sizeof( message ) );

	CDC_Put32( message + 8, transaction );

	CDC_Put32( message + 12, error );

	MBIM_SendControl( unit, message, sizeof( message ), 1000000U );
}

// --

U32
MBIM_BeginExchange( struct devUnit *unit, U32 type, U8 *request, U16 size, U64 start, U32 timeout )
{
	U32 id;

	id = ++unit->unit_MBIMTransaction;

	if ( ! id )
	{
		id = ++unit->unit_MBIMTransaction;
	}

	CDC_Put32( request, type );

	CDC_Put32( request + 4, size );

	CDC_Put32( request + 8, id );

	if ( ( ! DrainPending( unit, start, timeout ) ) || ( ! MBIM_SendMessage( unit, request, size, start, timeout ) ) )
	{
		return ( 0 );
	}

	if ( type == MBIM_OPEN )
	{
		unit->unit_MBIMOpenSent = TRUE;
	}

	return ( id );
}

// --

U32
MBIM_Exchange( struct devUnit *unit, U32 type, U8 *request, U16 size, U32 timeout )
{
	struct MBIMFragmentState state;
	struct USB2_EPResource *notify;
	struct USB2_IORequest *io;

	const U8 *event;
	U8 *fragment;
	U64 start;
	U64 last;
	U32 remaining;
	U32 id;
	U32 length;
	U32 reply_type;
	S32 error;
	S32 result;

	notify = unit->unit_ECMNotify;
	io = notify->IORequests[0];
	event = notify->Buffers[0];
	fragment = unit->unit_MBIMReply + MBIM_LOGICAL_BUFFER;

	memset( &state, 0, sizeof( state ) );

	start = MBIM_Now();

	id = MBIM_BeginExchange( unit, type, request, size, start, timeout );

	if ( ! id )
	{
		return ( 0 );
	}

	last = start;
	error = 0;

	for( ;; )
	{
		remaining = MBIM_Remaining( start, timeout );

		if ( state.Next )
		{
			remaining = MIN( remaining, MBIM_Remaining( last, MBIM_FRAGMENT_TIMEOUT ) );
		}

		if ( ! remaining )
		{
			break;
		}

		io->io_Command = CMD_READ;
		io->io_Data = notify->Buffers[0];
		io->io_Length = notify->EndPointMax;
		io->io_TimeOut = remaining;

		error = MBIM_TimedIO( unit, io, remaining );

		if ( ( ! io->io_Error ) && ( io->io_Actual >= 8 ) && ( io->io_Actual <= notify->EndPointMax ) &&
			( CDC_Get32( event ) == 0x01a1 ) && ( CDC_Get32( event + 4 ) == unit->unit_USBInterface->IFC_Num ) )
		{
			unit->unit_MBIMPendingResponses++;
		}

		if ( error )
		{
			break;
		}

		if ( ! unit->unit_MBIMPendingResponses )
		{
			continue;
		}

		remaining = MBIM_Remaining( start, timeout );

		if ( state.Next )
		{
			remaining = MIN( remaining, MBIM_Remaining( last, MBIM_FRAGMENT_TIMEOUT ) );
		}

		if ( ! remaining )
		{
			break;
		}

		error = ReadFragment( unit, fragment, remaining, &length );

		ReadIndication( unit, fragment, length );

		if ( error )
		{
			break;
		}

		if ( ( ! MBIM_Remaining( start, timeout ) ) ||
			( ( state.Next ) && ( ! MBIM_Remaining( last, MBIM_FRAGMENT_TIMEOUT ) ) ) )
		{
			break;
		}

		if ( length < 12 )
		{
			continue;
		}

		reply_type = CDC_Get32( fragment );

		if ( CDC_Get32( fragment + 8 ) != id )
		{
			continue;
		}

		if ( reply_type == MBIM_FUNCTION_ERROR )
		{
			if ( ( length >= 16 ) && ( CDC_Get32( fragment + 4 ) == 16 ) )
			{
				IExec->DebugPrintF( "USB2 MBIM: function protocol error %lu\n", CDC_Get32( fragment + 12 ) );
			}
			else
			{
				MBIM_SendHostError( unit, id, MBIM_ERROR_LENGTH );
			}

			return ( 0 );
		}

		if ( reply_type != ( type | MBIM_DONE ) )
		{
			continue;
		}

		if ( type != MBIM_COMMAND )
		{
			if ( ( length < 16 ) || ( CDC_Get32( fragment + 4 ) != 16 ) )
			{
				return ( 0 );
			}

			memcpy( unit->unit_MBIMReply, fragment, 16 );

			return ( 16 );
		}

		result = MBIM_Assemble( &state, unit->unit_MBIMReply, MBIM_LOGICAL_BUFFER,
			fragment, length, unit->unit_MBIMControlSize, MBIM_COMMAND_HEADER );

		if ( result < 0 )
		{
			MBIM_SendHostError( unit, id, -result );

			return ( 0 );
		}

		if ( result )
		{
			return ( result );
		}

		last = MBIM_Now();
	}

	if ( ( state.Next ) && ( error != USB2Err_Device_Detached ) )
	{
		MBIM_SendHostError( unit, id,
			( ( ! error ) || ( error == USB2Err_Host_Timeout ) ) ? MBIM_ERROR_TIMEOUT_FRAGMENT : MBIM_ERROR_CANCEL );
	}

	return ( 0 );
}

// --
