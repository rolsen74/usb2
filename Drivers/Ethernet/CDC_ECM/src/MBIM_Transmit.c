
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

// --

S32
MBIM_SendControl( struct devUnit *unit, U8 *message, U16 length, U32 timeout )
{
	return ( ! MBIM_Control( unit, message, length, FALSE, MIN( timeout, 1000000U ) ) );
}

// --

S32
MBIM_SendMessage( struct devUnit *unit, const U8 *message, U16 length, U64 start, U32 timeout )
{
	U8 *fragment;
	U64 last;
	U32 capacity;
	U32 count;
	U32 index;
	U32 offset;
	U32 chunk;
	U32 wire;
	U32 remaining;
	S32 sent;

	if ( length <= unit->unit_MBIMControlSize )
	{
		remaining = MBIM_Remaining( start, timeout );

		return ( ( remaining ) && ( MBIM_SendControl( unit, (U8 *) message, length, remaining ) ) );
	}

	if ( ( CDC_Get32( message ) != MBIM_COMMAND ) || ( unit->unit_MBIMControlSize < MBIM_CONTROL_MIN ) )
	{
		return ( FALSE );
	}

	fragment = unit->unit_MBIMReply + MBIM_LOGICAL_BUFFER;
	capacity = unit->unit_MBIMControlSize - MBIM_FRAGMENT_HEADER;
	offset = MBIM_FRAGMENT_HEADER;
	count = ( length - offset + capacity - 1 ) / capacity;
	last = start;

	for( index = 0; index < count; index++ )
	{
		remaining = MBIM_Remaining( start, timeout );

		if ( index )
		{
			remaining = MIN( remaining, MBIM_Remaining( last, MBIM_FRAGMENT_TIMEOUT ) );
		}

		if ( ! remaining )
		{
			if ( index )
			{
				MBIM_SendHostError( unit, CDC_Get32( message + 8 ), MBIM_ERROR_CANCEL );
			}

			return ( FALSE );
		}

		chunk = MIN( length - offset, capacity );
		wire = MBIM_FRAGMENT_HEADER + chunk;

		memcpy( fragment, message, 12 );

		CDC_Put32( fragment + 4, wire );

		CDC_Put32( fragment + 12, count );

		CDC_Put32( fragment + 16, index );

		memcpy( fragment + MBIM_FRAGMENT_HEADER, message + offset, chunk );

		sent = MBIM_SendControl( unit, fragment, wire, remaining );

		MBIM_ClearSecret( fragment, wire );

		if ( ! sent )
		{
			MBIM_SendHostError( unit, CDC_Get32( message + 8 ), MBIM_ERROR_CANCEL );

			return ( FALSE );
		}

		last = MBIM_Now();
		offset += chunk;
	}

	return ( TRUE );
}

// --
