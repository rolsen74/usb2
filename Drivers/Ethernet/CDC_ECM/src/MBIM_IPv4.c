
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
MBIM_DecodeIPv4( struct MBIMIPConfig *config, const U8 *data, U32 length )
{
	static const U8 fallback_gateway[4] = { 169, 254, 0, 1 };

	U32 offset;
	U32 count;
	U32 flags;
	U32 mtu;

	flags = CDC_Get32( data + 4 );
	count = CDC_Get32( data + 12 );
	offset = CDC_Get32( data + 16 );

	if ( ( ! ( flags & 1 ) ) || ( ! count ) || ( count > length / 8 ) ||
		( ! MBIM_ConfigRange( offset, count * 8, length ) ) || ( CDC_Get32( data + offset ) > 32 ) ||
		( ! data[offset + 4] ) || ( data[offset + 4] >= 224 ) )
	{
		return ( FALSE );
	}

	config->IPv4Prefix = CDC_Get32( data + offset );

	memcpy( config->IPv4Address, data + offset + 4, 4 );

	offset = CDC_Get32( data + 28 );

	if ( ( flags & 2 ) && ( MBIM_ConfigRange( offset, 4, length ) ) && ( CDC_Get32( data + offset ) ) )
	{
		memcpy( config->IPv4Gateway, data + offset, 4 );
	}
	else
	{
		memcpy( config->IPv4Gateway, fallback_gateway, 4 );

		if ( ! memcmp( config->IPv4Address, config->IPv4Gateway, 4 ) )
		{
			config->IPv4Gateway[3] = 2;
		}
	}

	offset = CDC_Get32( data + 40 );
	count = MIN( CDC_Get32( data + 36 ), 2 );

	if ( ( flags & 4 ) && ( count ) && ( MBIM_ConfigRange( offset, count * 4, length ) ) )
	{
		memcpy( config->IPv4DNS, data + offset, count * 4 );
	}

	mtu = CDC_Get32( data + 52 );

	if ( ( flags & 8 ) && ( mtu >= 68 ) && ( mtu < config->MTU ) )
	{
		config->MTU = mtu;
	}

	return ( TRUE );
}

// --
