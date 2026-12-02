
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_RX_FCS_STRIPPED 0x0001
#define NCM_RX_VLAN_STRIPPED 0x0008
#define NCM_RX_COALESCED 0x0010
#define NCM_RX_FCS_ERROR 0x0001

// --

static S32
NCM_ExtendedPackets( struct devUnit *unit, U8 *buffer, U32 block, U32 ndp, U32 *used )
{
	U32 next;
	U32 offset;
	U32 frame;
	U32 length;
	U32 fcs;
	U16 status;
	U16 errors;

	while( ndp )
	{
		next = CDC_Get32( buffer + ndp + 4 );

		offset = CDC_Get32( buffer + ndp + 8 );

		if ( ! offset )
		{
			return ( next == 0 );
		}

		length = CDC_Get32( buffer + ndp + 12 ) & 0x000fffffU;

		status = CDC_Get16( buffer + ndp + 16 );

		errors = CDC_Get16( buffer + ndp + 18 );

		fcs = ( status & NCM_RX_FCS_STRIPPED ) ? 0 : 4;
		frame = ndp + offset;

		if ( used )
		{
			if ( ( offset <= NCM_NDPX_SIZE ) || ( offset > block - ndp ) || ( length > block - frame ) ||
				( ( next ) && ( ( offset > next ) || ( length > next - offset ) ) ) ||
				( length < ( fcs ? 64U : 14U ) ) || ( length > ETHERNET_MTU + fcs ) ||
				( status & ( NCM_RX_VLAN_STRIPPED | NCM_RX_COALESCED ) ) ||
				( ! NCM_ReserveRX( used, frame, length ) ) )
			{
				return ( FALSE );
			}

			if ( ( ! ( errors & NCM_RX_FCS_ERROR ) ) && ( fcs ) &&
				( CDC_Get32( buffer + frame + length - fcs ) != CDC_EthernetCRC( buffer + frame, length - fcs ) ) )
			{
				return ( FALSE );
			}
		}
		else if ( ! ( errors & NCM_RX_FCS_ERROR ) )
		{
			ReadPacket( unit, buffer + frame, length - fcs );
		}

		ndp = next ? ndp + next : 0;
	}

	return ( TRUE );
}

// --

S32
NCM_DecodeExtendedRX( struct devUnit *unit, U8 *buffer, U32 size )
{
	U32 used[NCM_RECEIVE_MAX / 32];
	U32 block;
	U32 first;
	U32 ndp;
	U32 next;

	if ( ! size )
	{
		return ( TRUE );
	}

	if ( ( size < NCM_NTHX_SIZE ) || ( size > unit->unit_CDCReceiveSize ) || ( size > NCM_RECEIVE_MAX ) ||
		( memcmp( buffer, "ncmx", 4 ) ) || ( CDC_Get16( buffer + 4 ) != NCM_NTHX_SIZE ) )
	{
		return ( FALSE );
	}

	block = CDC_Get32( buffer + 8 );

	first = CDC_Get32( buffer + 12 );

	if ( ( ! block ) && ( size < unit->unit_CDCReceiveSize ) )
	{
		block = size;
	}

	if ( ( block < NCM_NTHX_SIZE ) || ( block > size ) || ( ! first ) )
	{
		return ( FALSE );
	}

	memset( used, 0, ( ( block + 31 ) / 32 ) * sizeof( used[0] ) );

	for( ndp = first; ndp; )
	{
		if ( ( ndp < NCM_NTHX_SIZE ) || ( ndp > block ) || ( block - ndp < NCM_NDPX_SIZE ) ||
			( ndp & ( unit->unit_NCMRxAlignment - 1 ) ) || ( memcmp( buffer + ndp, "ncxr", 4 ) ) ||
			( ! NCM_ReserveRX( used, ndp, NCM_NDPX_SIZE ) ) )
		{
			return ( FALSE );
		}

		next = CDC_Get32( buffer + ndp + 4 );

		if ( ( next ) && ( ( next < NCM_NDPX_SIZE ) || ( next > block - ndp ) || ( next & 3 ) ) )
		{
			return ( FALSE );
		}

		ndp = next ? ndp + next : 0;
	}

	if ( ! NCM_ExtendedPackets( unit, buffer, block, first, used ) )
	{
		return ( FALSE );
	}

	return ( NCM_ExtendedPackets( unit, buffer, block, first, NULL ) );
}

// --
