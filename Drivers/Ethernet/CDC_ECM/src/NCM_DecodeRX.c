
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
NCM_ReserveRX( U32 *used, U32 offset, U32 length )
{
	U32 first;
	U32 last;
	U32 index;
	U32 mask;

	first = offset / 32;
	last = ( offset + length - 1 ) / 32;

	for( index = first; index <= last; index++ )
	{
		mask = ~0U;

		if ( index == first )
		{
			mask <<= offset % 32;
		}

		if ( index == last )
		{
			mask &= ~0U >> ( 31 - ( offset + length - 1 ) % 32 );
		}

		if ( used[index] & mask )
		{
			return ( FALSE );
		}

		used[index] |= mask;
	}

	return ( TRUE );
}

// --

static S32
NCM_DatagramsRX( struct devUnit *unit, U8 *buffer, U32 block, U32 ndp, U32 *used )
{
	U32 nth_size;
	U32 ndp_header;
	U32 width;
	U32 end;
	U32 entry;
	U32 frame;
	U32 bytes;
	U32 fcs;
	S32 format32;
	S32 mbim;

	format32 = unit->unit_NCMFormat32;
	mbim = unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM;
	nth_size = format32 ? NCM_NTH32_SIZE : NCM_NTH16_SIZE;
	ndp_header = format32 ? NCM_NDP32_HEADER : NCM_NDP16_HEADER;
	width = format32 ? 4 : 2;

	while( ndp )
	{
		fcs = ( ( ! mbim ) && ( buffer[ndp + 3] == '1' ) ) ? 4 : 0;

		end = ndp + CDC_Get16( buffer + ndp + 4 );

		for( entry = ndp + ndp_header; entry < end; entry += 2 * width )
		{
			frame = format32 ? CDC_Get32( buffer + entry ) : CDC_Get16( buffer + entry );

			bytes = format32 ? CDC_Get32( buffer + entry + width ) : CDC_Get16( buffer + entry + width );

			if ( ( ! frame ) || ( ! bytes ) )
			{
				break;
			}

			if ( used )
			{
				// Some devices align the Ethernet header instead of the payload.
				if ( ( frame < nth_size ) || ( frame > block ) || ( bytes > block - frame ) ||
					( ( ! mbim ) && ( ( bytes < ( fcs ? 64U : 14U ) ) || ( bytes > ETHERNET_MTU + fcs ) ) ) ||
					( ! NCM_ReserveRX( used, frame, bytes ) ) )
				{
					return ( FALSE );
				}

				if ( ( fcs ) && ( CDC_Get32( buffer + frame + bytes - fcs ) != CDC_EthernetCRC( buffer + frame, bytes - fcs ) ) )
				{
					return ( FALSE );
				}
			}
			else if ( ! mbim )
			{
				ReadPacket( unit, buffer + frame, bytes - fcs );
			}
			else if ( ! memcmp( buffer + ndp, format32 ? "ips" : "IPS", 3 ) )
			{
				if ( buffer[ndp + 3] )
				{
					MBIM_StreamReceive( unit, USB2_MBIM_IP, buffer[ndp + 3], buffer + frame, bytes );
				}
				else
				{
					MBIM_Receive( unit, buffer + frame, bytes );
				}
			}
			else if ( ! memcmp( buffer + ndp, format32 ? "dss" : "DSS", 3 ) )
			{
				MBIM_StreamReceive( unit, USB2_MBIM_DSS, buffer[ndp + 3], buffer + frame, bytes );
			}
		}

		if ( entry == end )
		{
			return ( FALSE );
		}

		ndp = format32 ? CDC_Get32( buffer + ndp + 8 ) : CDC_Get16( buffer + ndp + 6 );
	}

	return ( TRUE );
}

// --

S32
NCM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size )
{
	U32 used[NCM_RECEIVE_MAX / 32];
	U32 nth_size;
	U32 ndp_min;
	U32 width;
	U32 block;
	U32 first;
	U32 next;
	U32 length;
	S32 format32;
	S32 mbim;

	if ( ! size )
	{
		return ( TRUE );
	}

	format32 = unit->unit_NCMFormat32;
	mbim = unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM;
	nth_size = format32 ? NCM_NTH32_SIZE : NCM_NTH16_SIZE;
	ndp_min = format32 ? NCM_NDP32_SIZE : NCM_NDP16_SIZE;
	width = format32 ? 4 : 2;

	if ( ( size < nth_size ) || ( size > unit->unit_CDCReceiveSize ) || ( size > NCM_RECEIVE_MAX ) ||
		( memcmp( buffer, format32 ? "ncmh" : "NCMH", 4 ) ) || ( CDC_Get16( buffer + 4 ) != nth_size ) )
	{
		return ( FALSE );
	}

	block = format32 ? CDC_Get32( buffer + 8 ) : CDC_Get16( buffer + 8 );

	first = format32 ? CDC_Get32( buffer + 12 ) : CDC_Get16( buffer + 10 );

	if ( ( ! block ) && ( size < unit->unit_CDCReceiveSize ) )
	{
		block = size;
	}

	if ( ( block < nth_size ) || ( block > size ) || ( ( ! first ) && ( ! mbim ) ) )
	{
		return ( FALSE );
	}

	memset( used, 0, ( ( block + 31 ) / 32 ) * sizeof( used[0] ) );

	// Reserve every table before checking datagram offsets.
	for( next = first; next; )
	{
		if ( ( next < nth_size ) || ( next > block ) || ( block - next < ndp_min ) ||
			( next & ( unit->unit_NCMRxAlignment - 1 ) ) )
		{
			return ( FALSE );
		}

		length = CDC_Get16( buffer + next + 4 );

		if ( ( length < ndp_min ) || ( length > block - next ) || ( length % ( 2 * width ) ) ||
			( ( ! mbim ) && ( ( memcmp( buffer + next, format32 ? "ncm" : "NCM", 3 ) ) ||
				( ( buffer[next + 3] != '0' ) && ( buffer[next + 3] != '1' ) ) ) ) ||
			( ! NCM_ReserveRX( used, next, length ) ) )
		{
			return ( FALSE );
		}

		next = format32 ? CDC_Get32( buffer + next + 8 ) : CDC_Get16( buffer + next + 6 );
	}

	// Validate the full block before delivering any packets.
	if ( ! NCM_DatagramsRX( unit, buffer, block, first, used ) )
	{
		return ( FALSE );
	}

	return ( NCM_DatagramsRX( unit, buffer, block, first, NULL ) );
}

// --
