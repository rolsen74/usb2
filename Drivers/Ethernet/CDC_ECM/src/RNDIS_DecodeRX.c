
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
RNDIS_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size )
{
	U32 length;
	U32 offset;
	U32 frame;

	while( size >= RNDIS_HEADER )
	{
		length = CDC_Get32( buffer + 4 );
		offset = CDC_Get32( buffer + 8 );
		frame = CDC_Get32( buffer + 12 );

		if ( ( CDC_Get32( buffer ) != 1 ) || ( length < RNDIS_HEADER ) ||
			( length > size ) || ( offset < RNDIS_HEADER - 8 ) ||
			( offset > length - 8 ) || ( frame > length - 8 - offset ) ||
			( frame < 14 ) || ( frame > ETHERNET_MTU ) )
		{
			return ( FALSE );
		}

		ReadPacket( unit, buffer + 8 + offset, frame );

		RNDIS_Activity( unit );

		buffer += length;
		size -= length;
	}

	while( size )
	{
		if ( *buffer++ )
		{
			return ( FALSE );
		}

		size--;
	}

	return ( TRUE );
}

// --
