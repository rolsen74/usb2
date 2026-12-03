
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

static S32
IsUnicast( const U8 *address )
{
	static const U8 zero[16];
	static const U8 loopback[16] = { [15] = 1 };

	return ( ( address[0] != 0xff ) && ( memcmp( address, zero, sizeof( zero ) ) ) &&
		( memcmp( address, loopback, sizeof( loopback ) ) ) );
}

// --

S32
MBIM_DecodeIPv6( struct MBIMIPConfig *config, const U8 *data, U32 length )
{
	static const U8 fallback[16] = { 0xfe, 0x80, [15] = 1 };

	const U8 *entry;
	U32 flags;
	U32 count;
	U32 offset;
	U32 prefix;
	U32 index;
	U32 mtu;

	flags = CDC_Get32( data + 8 );
	count = CDC_Get32( data + 20 );
	offset = CDC_Get32( data + 24 );

	if ( ( ! ( flags & 1 ) ) || ( ! count ) || ( count > length / 20 ) ||
		( ! MBIM_ConfigRange( offset, count * 20, length ) ) )
	{
		return ( FALSE );
	}

	entry = data + offset;

	while( count )
	{
		prefix = CDC_Get32( entry );

		if ( ( prefix <= 128 ) && ( IsUnicast( entry + 4 ) ) &&
			( ( entry[4] != 0xfe ) || ( ( entry[5] & 0xc0 ) != 0x80 ) ) )
		{
			break;
		}

		entry += 20;
		count--;
	}

	if ( ! count )
	{
		return ( FALSE );
	}

	config->IPv6Prefix = prefix;

	memcpy( config->IPv6Address, entry + 4, 16 );

	offset = CDC_Get32( data + 32 );

	if ( ( flags & 2 ) && ( MBIM_ConfigRange( offset, 16, length ) ) && ( IsUnicast( data + offset ) ) &&
		( memcmp( config->IPv6Address, data + offset, 16 ) ) )
	{
		memcpy( config->IPv6Gateway, data + offset, 16 );
	}
	else
	{
		memcpy( config->IPv6Gateway, fallback, 16 );
	}

	count = CDC_Get32( data + 44 );
	offset = CDC_Get32( data + 48 );

	if ( ( flags & 4 ) && ( count ) && ( count <= length / 16 ) &&
		( MBIM_ConfigRange( offset, count * 16, length ) ) )
	{
		count = MIN( count, 2 );

		for( index = 0; index < count; index++ )
		{
			entry = data + offset + index * 16;

			if ( IsUnicast( entry ) )
			{
				memcpy( config->IPv6DNS[index], entry, 16 );
			}
		}
	}

	mtu = CDC_Get32( data + 56 );

	if ( ( flags & 8 ) && ( mtu ) )
	{
		config->MTU = MIN( config->MTU, mtu );
	}

	return ( config->MTU >= MBIM_IPV6_MIN_MTU );
}

// --
