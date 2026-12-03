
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
NCM_FrameDatagram( struct devUnit *unit, U8 *buffer, U32 frame, U32 length, const U8 *signature )
{
	U8 *ndp;
	U32 ndp_offset;
	U32 block;
	U32 align_mask;

	ndp_offset = unit->unit_NCMNDP;
	align_mask = unit->unit_NCMTxAlignment - 1;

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

		memcpy( ndp, signature, 4 );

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

		memcpy( ndp, signature, 4 );

		CDC_Put16( ndp + 4, NCM_NDP16_SIZE );

		CDC_Put16( ndp + 8, frame );

		CDC_Put16( ndp + 10, length );
	}

	return ( block );
}

// --

U32
NCM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length )
{
	const U8 *signature;
	U32 header;
	U32 frame;
	U32 start;
	U32 ndp_size;
	U32 ethernet;

	if ( unit->unit_NCMExtended )
	{
		return ( NCM_FrameExtendedTX( unit, buffer, length, 0, 0 ) );
	}

	frame = unit->unit_NCMFrame;
	header = ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ? 14 : 0;
	length -= header;

	if ( header )
	{
		length = MBIM_IPLength( buffer + header, length );
		signature = (const U8 *) ( unit->unit_NCMFormat32 ? "ips\0" : "IPS\0" );
	}
	else
	{
		ndp_size = unit->unit_NCMFormat32 ? NCM_NDP32_SIZE : NCM_NDP16_SIZE;
		start = unit->unit_NCMFormat32 ? NCM_NTH32_SIZE : NCM_NTH16_SIZE;

		if ( unit->unit_NCMNDP )
		{
			start = unit->unit_NCMNDP + ndp_size;
		}

		ethernet = NCM_TxEthernetHeader( buffer, length );

		frame = NCM_FrameOffset( unit->unit_NCMTxDivisor, unit->unit_NCMTxRemainder, start, ethernet );
		signature = (const U8 *) ( unit->unit_NCMFormat32 ? "ncm0" : "NCM0" );
	}

	memmove( buffer + frame, buffer + header, length );

	return ( NCM_FrameDatagram( unit, buffer, frame, length, signature ) );
}

// --
