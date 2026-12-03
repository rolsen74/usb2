
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_RX_METADATA_COUNTS 0x0020
#define NCM_RX_FLAGS_TCP 0x02
#define NCM_RX_FLAGS_UDP 0x03
#define NCM_RX_FLAGS_IP4 0x08
#define NCM_RX_FLAGS_IP6 0x0c

// --

static U32
NCM_CoalescedIPv6Header( const U8 *ip, U32 length, U8 *protocol )
{
	U32 header;
	U32 extension;

	header = 40;
	*protocol = ip[6];

	while( ( *protocol == 0 ) || ( *protocol == 43 ) || ( *protocol == 60 ) )
	{
		if ( length - header < 8 )
		{
			return ( 0 );
		}

		extension = ( (U32) ip[header + 1] + 1 ) * 8;

		if ( extension > length - header )
		{
			return ( 0 );
		}

		*protocol = ip[header];
		header += extension;
	}

	return ( header );
}

// --

S32
NCM_ValidateCoalescing( const struct devUnit *unit, struct USB2NCMRxFrame *meta, const U8 *ndp, const U8 *packet, U32 length )
{
	const U8 *ip;
	U32 ethernet;
	U32 header;
	U32 payload;
	U32 segment;
	U32 count;
	U32 kind;
	U16 type;
	U16 status;
	U8 protocol;
	U8 flags;

	status = CDC_Get16( ndp + 16 );

	if ( ( ! ( status & 1 ) ) ||
		( CDC_Get16( ndp + 18 ) & 7 ) || ( length > unit->unit_NCMRx.MaximumCoalesced ) )
	{
		return ( FALSE );
	}

	ethernet = NCM_TxEthernetHeader( packet, length );

	if ( ! ethernet )
	{
		return ( FALSE );
	}

	type = NCM_GetNetwork16( packet + ethernet - 2 );

	ip = packet + ethernet;
	length -= ethernet;
	flags = ndp[15] & 15;

	if ( ( type == NCM_ETHERTYPE_IPV4 ) && ( length >= 20 ) && ( ( ip[0] >> 4 ) == 4 ) )
	{
		header = ( ip[0] & 15 ) * 4;
		protocol = ip[9];
		kind = flags & 0x0c;

		if ( ( kind != NCM_RX_FLAGS_IP4 ) || ( header < 20 ) || ( header > length ) ||
			( NCM_GetNetwork16( ip + 2 ) != length ) || ( NCM_GetNetwork16( ip + 6 ) & 0xbfff ) )
		{
			return ( FALSE );
		}

		kind = USB2_NCM_COALESCE_TCP4;
	}
	else if ( ( type == NCM_ETHERTYPE_IPV6 ) && ( length >= 40 ) && ( ( ip[0] >> 4 ) == 6 ) )
	{
		if ( ( ( flags & 0x0c ) != NCM_RX_FLAGS_IP6 ) || ( 40U + NCM_GetNetwork16( ip + 4 ) != length ) )
		{
			return ( FALSE );
		}

		header = NCM_CoalescedIPv6Header( ip, length, & protocol );

		if ( ! header )
		{
			return ( FALSE );
		}

		kind = USB2_NCM_COALESCE_TCP6;
	}
	else
	{
		return ( FALSE );
	}

	payload = length - header;
	meta->CountsValid = ( status & NCM_RX_METADATA_COUNTS ) != 0;
	count = 0;
	segment = 0;

	if ( meta->CountsValid )
	{
		count = CDC_Get16( ndp + 28 );

		segment = CDC_Get16( ndp + 30 );
	}

	if ( ( protocol == NCM_IPPROTO_TCP ) && ( ( flags & 3 ) == NCM_RX_FLAGS_TCP ) )
	{
		if ( ( payload < 20 ) || ( ( meta->CountsValid ) && ( ( ! count ) || ( ( count < 2 ) && ( ! segment ) ) ) ) )
		{
			return ( FALSE );
		}

		header = ( ip[header + 12] >> 4 ) * 4;

		if ( ( header < 20 ) || ( header > payload ) ||
			( ( payload > header ) && ( count > payload - header ) ) )
		{
			return ( FALSE );
		}

		meta->DuplicateAcks = segment;
	}
	else if ( ( protocol == NCM_IPPROTO_UDP ) && ( ( flags & 3 ) == NCM_RX_FLAGS_UDP ) )
	{
		if ( ( payload <= 8 ) || ( NCM_GetNetwork16( ip + header + 4 ) != payload ) )
		{
			return ( FALSE );
		}

		if ( ( meta->CountsValid ) && ( ( count < 2 ) || ( ! segment ) ||
			( ethernet + header + 8 >= ETHERNET_MTU ) ||
			( segment > ETHERNET_MTU - ( ethernet + header + 8 ) ) ||
			( payload - 8 <= segment * ( count - 1 ) ) || ( payload - 8 > segment * count ) ) )
		{
			return ( FALSE );
		}

		kind <<= 2;
		meta->UDPSegmentSize = segment;
	}
	else
	{
		return ( FALSE );
	}

	if ( ! ( unit->unit_NCMRx.Coalesce & kind ) )
	{
		return ( FALSE );
	}

	meta->CoalesceType = kind;
	meta->SegmentCount = count;

	return ( TRUE );
}

// --
