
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
MBIM_Assemble( struct MBIMFragmentState *state, U8 *buffer, U32 capacity,
	const U8 *fragment, U32 length, U32 control_size, U32 header )
{
	U32 declared;
	U32 count;
	U32 index;
	U32 info;
	U32 payload;
	U32 expected_count;
	U32 skip;
	U32 chunk;

	if ( ( length < MBIM_FRAGMENT_HEADER ) || ( length > control_size ) )
	{
		return ( -MBIM_ERROR_LENGTH );
	}

	declared = CDC_Get32( fragment + 4 );

	count = CDC_Get32( fragment + 12 );
	index = CDC_Get32( fragment + 16 );

	if ( ( ! count ) || ( index != state->Next ) || ( index >= count ) ||
		( ( index ) && ( count != state->Total ) ) )
	{
		return ( -MBIM_ERROR_FRAGMENT_SEQUENCE );
	}

	if ( ( declared < MBIM_FRAGMENT_HEADER ) || ( declared > length ) ||
		( ( count > 1 ) && ( declared != length ) ) )
	{
		return ( -MBIM_ERROR_LENGTH );
	}

	length = declared;
	skip = MBIM_FRAGMENT_HEADER;

	if ( ! index )
	{
		if ( length < header )
		{
			return ( -MBIM_ERROR_LENGTH );
		}

		info = CDC_Get32( fragment + header - 4 );

		if ( info > capacity - header )
		{
			return ( -MBIM_ERROR_LENGTH );
		}

		state->Expected = header + info;
		state->Total = count;
		state->Length = 0;
		skip = 0;

		payload = control_size - MBIM_FRAGMENT_HEADER;
		expected_count = ( state->Expected - MBIM_FRAGMENT_HEADER + payload - 1 ) / payload;

		if ( count != expected_count )
		{
			return ( -MBIM_ERROR_LENGTH );
		}

		// Preserve legacy padding tolerance on single-fragment replies.
		if ( ( count == 1 ) && ( length > state->Expected ) )
		{
			length = state->Expected;
		}
	}

	chunk = length - skip;

	if ( ( ! chunk ) || ( chunk > state->Expected - state->Length ) ||
		( ( index + 1 < count ) && ( length != control_size ) ) )
	{
		return ( -MBIM_ERROR_LENGTH );
	}

	memcpy( buffer + state->Length, fragment + skip, chunk );

	state->Length += chunk;
	state->Next++;

	if ( state->Next != count )
	{
		return ( 0 );
	}

	if ( state->Length != state->Expected )
	{
		return ( -MBIM_ERROR_LENGTH );
	}

	CDC_Put32( buffer + 4, state->Length );

	CDC_Put32( buffer + 12, 1 );

	CDC_Put32( buffer + 16, 0 );

	return ( state->Length );
}

// --
