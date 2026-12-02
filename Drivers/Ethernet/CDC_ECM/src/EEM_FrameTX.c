
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

U32
EEM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length )
{
	U32 crc;

	crc = CDC_EthernetCRC( buffer, length );

	memmove( buffer + 2, buffer, length );

	CDC_Put16( buffer, 0x4000 | ( length + 4 ) );

	CDC_Put16( buffer + 2 + length, crc );

	CDC_Put16( buffer + 4 + length, crc >> 16 );

	length += 6;

	if ( ! ( length % unit->unit_USBBulkOut->EndPointMax ) )
	{
		CDC_Put16( buffer + length, 0 );

		length += 2;
	}

	return ( length );
}

// --
