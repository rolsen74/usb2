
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
RNDIS_FrameTX( struct devUnit *unit, U8 *buffer, U32 length )
{
	U32 total;

	total = length + RNDIS_HEADER;

	memmove( buffer + RNDIS_HEADER, buffer, length );

	memset( buffer, 0, RNDIS_HEADER );

	CDC_Put32( buffer, 1 );

	CDC_Put32( buffer + 4, total );

	CDC_Put32( buffer + 8, RNDIS_HEADER - 8 );

	CDC_Put32( buffer + 12, length );

	if ( ! ( total % unit->unit_USBBulkOut->EndPointMax ) )
	{
		buffer[total++] = 0;
	}

	return ( total );
}

// --
