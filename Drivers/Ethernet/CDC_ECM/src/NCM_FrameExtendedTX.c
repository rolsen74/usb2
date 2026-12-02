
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
NCM_FrameExtendedTX( struct devUnit *unit, U8 *buffer, U32 length )
{
	U8 *ndp;
	U32 frame;
	U32 padded;
	U32 crc;
	U32 block;

	frame = unit->unit_NCMFrame;
	padded = MAX( length, 60 );
	block = frame + padded + 4;

	memmove( buffer + frame, buffer, length );

	memset( buffer, 0, frame );

	memset( buffer + frame + length, 0, padded - length );

	// Include a software FCS and leave TxRequest clear.
	crc = CDC_EthernetCRC( buffer + frame, padded );

	CDC_Put32( buffer + frame + padded, crc );

	memcpy( buffer, "ncmx", 4 );

	CDC_Put16( buffer + 4, NCM_NTHX_SIZE );

	CDC_Put16( buffer + 6, unit->unit_NCMSequence++ );

	CDC_Put32( buffer + 8, block );

	CDC_Put32( buffer + 12, unit->unit_NCMNDP );

	ndp = buffer + unit->unit_NCMNDP;

	memcpy( ndp, "ncxt", 4 );

	CDC_Put32( ndp + 8, frame - unit->unit_NCMNDP );

	CDC_Put32( ndp + 12, padded + 4 );

	return ( block );
}

// --
