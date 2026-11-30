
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
NCM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length )
{
	U8 *ndp;
	U32 frame;
	U32 header;

	frame = unit->unit_NCMFrame;
	ndp = buffer + unit->unit_NCMNDP;
	header = ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ? 14 : 0;
	length -= header;

	if ( header )
	{
		length = ( (U32) buffer[16] << 8 ) | buffer[17];
	}

	memmove( buffer + frame, buffer + header, length );

	memset( buffer, 0, frame );

	memcpy( buffer, "NCMH", 4 );

	CDC_Put16( buffer + 4, 12 );

	CDC_Put16( buffer + 6, unit->unit_NCMSequence++ );

	CDC_Put16( buffer + 8, frame + length );

	CDC_Put16( buffer + 10, unit->unit_NCMNDP );

	memcpy( ndp, header ? "IPS\0" : "NCM0", 4 );

	CDC_Put16( ndp + 4, 16 );

	CDC_Put16( ndp + 8, frame );

	CDC_Put16( ndp + 10, length );

	return ( frame + length );
}

// --
