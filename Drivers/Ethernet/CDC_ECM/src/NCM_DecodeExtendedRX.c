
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
#define NCM_RX_L3_CHECKED 0x0002
#define NCM_RX_L4_CHECKED 0x0004
#define NCM_RX_VLAN_STRIPPED 0x0008
#define NCM_RX_COALESCED 0x0010
#define NCM_RX_FCS_ERROR 0x0001
#define NCM_RX_CHECKSUM_STATUS ( NCM_RX_L3_CHECKED | NCM_RX_L4_CHECKED )

// --

static void
NCM_CopyVLAN( U8 *tagged, const U8 *frame, U32 length, U16 tci )
{
	memcpy( tagged, frame, 12 );

	tagged[12] = 0x81;
	tagged[13] = 0;
	tagged[14] = tci >> 8;
	tagged[15] = tci;

	memcpy( tagged + 16, frame + 12, length - 12 );
}

// --

static void
NCM_DecodeRSS( const struct devUnit *unit, struct USB2NCMRxFrame *meta, const U8 *ndp )
{
	U8 type;

	type = ( ndp[14] >> 4 );

	if ( ( type ) && ( type <= USB2_NCM_RSS_UDP6_EXTENSIONS ) && ( unit->unit_NCMRx.Queues ) &&
		( unit->unit_NCMRx.RSS & ( 1U << ( type - 1 ) ) ) )
	{
		meta->RSSType = type;
		meta->RSSHash = CDC_Get32( ndp + 24 );
		meta->Queue = meta->RSSHash % unit->unit_NCMRx.Queues;
	}
}

// --

static void
NCM_ReceiveCoalesced( struct devUnit *unit, const U8 *ndp, const U8 *packet, U32 length, U32 vlan )
{
	struct USB2NCMRxFrame meta;

	U8 tag[4];
	U16 tci;

	memset( & meta, 0, sizeof( meta ) );

	if ( ( ! unit->unit_NCMRx.Coalesce ) || ( length + vlan > unit->unit_NCMRx.MaximumCoalesced ) ||
		( ! NCM_ValidateCoalescing( unit, & meta, ndp, packet, length ) ) )
	{
		unit->unit_BadData++;

		return;
	}

	NCM_DecodeRSS( unit, & meta, ndp );

	if ( vlan )
	{
		tci = CDC_Get16( ndp + 20 );

		tag[0] = 0x81;
		tag[1] = 0;
		tag[2] = tci >> 8;
		tag[3] = tci;
	}

	unit->unit_PacketsReceived++;

	UpdateThroughput( unit, 0, length + vlan );

	NCM_DeliverRxFrame( unit, & meta, packet, length, vlan ? tag : NULL );
}

// --

static S32
NCM_ExtendedPackets( struct devUnit *unit, U8 *buffer, U32 block, U32 ndp, U32 *used )
{
	struct USB2NCMRxFrame meta;

	U8 tagged[ETHERNET_MTU];
	U8 *packet;
	U32 next;
	U32 offset;
	U32 frame;
	U32 length;
	U32 fcs;
	U32 vlan;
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
		vlan = ( status & NCM_RX_VLAN_STRIPPED ) ? 4 : 0;
		frame = ndp + offset;

		if ( used )
		{
			if ( ( offset <= NCM_NDPX_SIZE ) || ( offset > block - ndp ) || ( length > block - frame ) ||
				( ( next ) && ( ( offset > next ) || ( length > next - offset ) ) ) ||
				( length < 14 ) ||
				( ( ! ( status & NCM_RX_COALESCED ) ) && ( ( length < 14 + fcs ) ||
					( ( fcs ) && ( length + vlan < 64 ) ) || ( length + vlan > ETHERNET_MTU + fcs ) ) ) ||
				( ! NCM_ReserveRX( used, frame, length ) ) )
			{
				return ( FALSE );
			}
		}

		if ( status & NCM_RX_COALESCED )
		{
			if ( ! used )
			{
				NCM_ReceiveCoalesced( unit, buffer + ndp, buffer + frame, length, vlan );
			}
		}
		else if ( ! ( errors & NCM_RX_FCS_ERROR ) )
		{
			packet = buffer + frame;

			// A retained FCS covers the original tagged frame.
			if ( ( vlan ) && ( ( ! used ) || ( fcs ) ) )
			{
				NCM_CopyVLAN( tagged, packet, length - fcs, CDC_Get16( buffer + ndp + 20 ) );

				packet = tagged;
			}

			if ( used )
			{
				if ( ( fcs ) && ( CDC_Get32( buffer + frame + length - fcs ) !=
					CDC_EthernetCRC( packet, length + vlan - fcs ) ) )
				{
					return ( FALSE );
				}
			}
			else if ( ( unit->unit_NCMRxChecksum ) && ( status & errors & NCM_RX_CHECKSUM_STATUS ) )
			{
				unit->unit_BadData++;
			}
			else
			{
				if ( unit->unit_NCMRx.RawReader )
				{
					memset( & meta, 0, sizeof( meta ) );

					NCM_DecodeRSS( unit, & meta, buffer + ndp );

					NCM_DeliverRxFrame( unit, & meta, packet, length + vlan - fcs, NULL );
				}

				ReadPacket( unit, packet, length + vlan - fcs );
			}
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
