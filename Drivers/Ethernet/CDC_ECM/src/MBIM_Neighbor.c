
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

#define IPV6_HEADER 40U
#define ICMPV6_HEADER 24U
#define ICMPV6 58U
#define NEIGHBOR_SOLICITATION 135U
#define NEIGHBOR_ADVERTISEMENT 136U

// --

static U32
AddWords( const U8 *data, U32 length, U32 sum )
{
	while( length >= 2 )
	{
		sum += ( (U32) data[0] << 8 ) | data[1];
		data += 2;
		length -= 2;
	}

	if ( length )
	{
		sum += (U32) data[0] << 8;
	}

	return ( sum );
}

// --

static U16
Checksum( const U8 *ip, U32 length )
{
	U32 sum;

	// The pseudo-header contains both addresses, the ICMPv6 length and next-header ID.
	sum = AddWords( ip + 8, 32, length + ICMPV6 );

	sum = AddWords( ip + IPV6_HEADER, length, sum );

	while ( sum >> 16 )
	{
		sum = ( sum & 0xffff ) + ( sum >> 16 );
	}

	return ( ~sum );
}

// --

static S32
ValidOptions( const U8 *options, U32 length, S32 dad )
{
	U32 bytes;

	while( length )
	{
		if ( length < 2 )
		{
			return ( FALSE );
		}

		bytes = options[1] * 8U;

		if ( ( ! bytes ) || ( bytes > length ) ||
			( ( options[0] == 1 ) && ( ( dad ) || ( bytes != 8 ) ) ) )
		{
			return ( FALSE );
		}

		options += bytes;
		length -= bytes;
	}

	return ( TRUE );
}

// --

S32
MBIM_ResolveIPv6( struct devUnit *unit, const U8 *frame, U32 length, const U8 *modem )
{
	static const U8 zero[16];
	static const U8 all_nodes[16] = { 0xff, 0x02, [15] = 1 };
	static const U8 all_nodes_mac[6] = { 0x33, 0x33, 0, 0, 0, 1 };
	static const U8 solicited[13] = { 0xff, 0x02, [11] = 1, [12] = 0xff };

	const U8 *ip;
	const U8 *notice;
	const U8 *gateway;
	const U8 *destination;
	U8 reply[14 + IPV6_HEADER + ICMPV6_HEADER + 8];
	U8 *reply_ip;
	U8 *advert;
	U32 payload;
	U16 checksum;
	S32 dad;
	S32 multicast;

	ip = frame + 14;
	notice = ip + IPV6_HEADER;
	gateway = unit->unit_MBIMIPConfig.IPv6Gateway;

	if ( ( ! memcmp( gateway, zero, 16 ) ) || ( length < IPV6_HEADER + ICMPV6_HEADER ) || ( ip[6] != ICMPV6 ) ||
		( notice[0] != NEIGHBOR_SOLICITATION ) || ( memcmp( notice + 8, gateway, 16 ) ) )
	{
		return ( FALSE );
	}

	destination = ip + 24;
	payload = length - IPV6_HEADER;

	dad = ! memcmp( ip + 8, zero, 16 );

	multicast = ( ! memcmp( destination, solicited, sizeof( solicited ) ) ) &&
		( ! memcmp( destination + 13, gateway + 13, 3 ) );

	if ( ( ip[7] != 255 ) || ( ip[8] == 0xff ) || ( notice[1] ) ||
		( ( ! multicast ) && ( ( dad ) || ( memcmp( destination, gateway, 16 ) ) ) ) ||
		( Checksum( ip, payload ) ) || ( ! ValidOptions( notice + ICMPV6_HEADER, payload - ICMPV6_HEADER, dad ) ) )
	{
		return ( TRUE );
	}

	memset( reply, 0, sizeof( reply ) );

	memcpy( reply, dad ? all_nodes_mac : frame + 6, 6 );

	memcpy( reply + 6, modem, 6 );

	reply[12] = 0x86;
	reply[13] = 0xdd;
	reply_ip = reply + 14;
	reply_ip[0] = 0x60;
	reply_ip[5] = ICMPV6_HEADER + 8;
	reply_ip[6] = ICMPV6;
	reply_ip[7] = 255;

	memcpy( reply_ip + 8, gateway, 16 );

	memcpy( reply_ip + 24, dad ? all_nodes : ip + 8, 16 );

	advert = reply_ip + IPV6_HEADER;
	advert[0] = NEIGHBOR_ADVERTISEMENT;
	// Router and, except for DAD, Solicited. A proxy keeps Override clear.
	advert[4] = dad ? 0x80 : 0xc0;

	memcpy( advert + 8, gateway, 16 );

	advert[24] = 2;
	advert[25] = 1;

	memcpy( advert + 26, modem, 6 );

	checksum = Checksum( reply_ip, ICMPV6_HEADER + 8 );
	advert[2] = checksum >> 8;
	advert[3] = checksum;

	ReadPacket( unit, reply, sizeof( reply ) );

	return ( TRUE );
}

// --
