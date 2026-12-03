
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

U32
NCM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length )
{
	U8 *ndp;
	U32 frame;
	U32 header;
	U32 ndp_offset;
	U32 block;
	U32 align_mask;

	if ( unit->unit_NCMExtended )
	{
		return ( NCM_FrameExtendedTX( unit, buffer, length ) );
	}

	frame = unit->unit_NCMFrame;
	header = ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ? 14 : 0;
	ndp_offset = unit->unit_NCMNDP;
	align_mask = unit->unit_NCMTxAlignment - 1;
	length -= header;

	if ( header )
	{
		length = MBIM_IPLength( buffer + header, length );
	}

	memmove( buffer + frame, buffer + header, length );

	memset( buffer, 0, frame );

	block = frame + length;

	if ( ! ndp_offset )
	{
		ndp_offset = ( block + align_mask ) & ~align_mask;
		block = ndp_offset + ( unit->unit_NCMFormat32 ? NCM_NDP32_SIZE : NCM_NDP16_SIZE );

		memset( buffer + frame + length, 0, block - frame - length );
	}

	ndp = buffer + ndp_offset;

	CDC_Put16( buffer + 6, unit->unit_NCMSequence++ );

	if ( unit->unit_NCMFormat32 )
	{
		memcpy( buffer, "ncmh", 4 );

		CDC_Put16( buffer + 4, NCM_NTH32_SIZE );

		CDC_Put32( buffer + 8, block );

		CDC_Put32( buffer + 12, ndp_offset );

		memcpy( ndp, header ? "ips\0" : "ncm0", 4 );

		CDC_Put16( ndp + 4, NCM_NDP32_SIZE );

		CDC_Put32( ndp + 16, frame );

		CDC_Put32( ndp + 20, length );
	}
	else
	{
		memcpy( buffer, "NCMH", 4 );

		CDC_Put16( buffer + 4, NCM_NTH16_SIZE );

		CDC_Put16( buffer + 8, block );

		CDC_Put16( buffer + 10, ndp_offset );

		memcpy( ndp, header ? "IPS\0" : "NCM0", 4 );

		CDC_Put16( ndp + 4, NCM_NDP16_SIZE );

		CDC_Put16( ndp + 8, frame );

		CDC_Put16( ndp + 10, length );
	}

	return ( block );
}

// --
