
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
NCM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size )
{
	U16 visited[64];
	U32 block;
	U32 next;
	U32 length;
	U32 frame;
	U32 bytes;
	U32 entry;
	U32 index;
	U32 count;
	S32 mbim;
	S32 deliver;

	if ( ! size )
	{
		return ( TRUE );
	}

	if ( ( size < 12 ) || ( memcmp( buffer, "NCMH", 4 ) ) || ( CDC_Get16( buffer + 4 ) != 12 ) )
	{
		return ( FALSE );
	}

	block = CDC_Get16( buffer + 8 );
	next = CDC_Get16( buffer + 10 );
	count = 0;
	mbim = unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM;

	if ( ! block )
	{
		block = size;
	}

	if ( ( block < 12 ) || ( block > size ) )
	{
		return ( FALSE );
	}

	while( next )
	{
		if ( ( next < 12 ) || ( next > block ) || ( block - next < 16 ) ||
			( next & 3 ) || ( count == sizeof( visited ) / sizeof( visited[0] ) ) )
		{
			return ( FALSE );
		}

		for( index = 0; index < count; index++ )
		{
			if ( visited[index] == next )
			{
				return ( FALSE );
			}
		}

		visited[count++] = next;

		length = CDC_Get16( buffer + next + 4 );

		if ( ( length < 16 ) || ( length > block - next ) || ( length & 3 ) ||
			( ( ! mbim ) && ( memcmp( buffer + next, "NCM0", 4 ) ) ) ||
			( CDC_Get32( buffer + next + length - 4 ) ) )
		{
			return ( FALSE );
		}

		deliver = ( ! mbim ) || ( ! memcmp( buffer + next, "IPS\0", 4 ) );

		for( entry = next + 8; entry < next + length - 4; entry += 4 )
		{
			frame = CDC_Get16( buffer + entry );

			bytes = CDC_Get16( buffer + entry + 2 );

			if ( ( ! frame ) && ( ! bytes ) )
			{
				break;
			}

			if ( ( frame < 12 ) || ( frame > block ) || ( bytes > block - frame ) ||
				( ! bytes ) || ( ( ! mbim ) && ( ( bytes < 14 ) || ( bytes > ETHERNET_MTU ) ) ) ||
				( ( frame < next + length ) && ( frame + bytes > next ) ) )
			{
				return ( FALSE );
			}

			if ( ! mbim )
			{
				ReadPacket( unit, buffer + frame, bytes );
			}
			else if ( deliver )
			{
				MBIM_Receive( unit, buffer + frame, bytes );
			}
		}

		next = CDC_Get16( buffer + next + 6 );
	}

	return ( TRUE );
}

// --
