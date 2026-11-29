
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Bridge.h"

#include <string.h>

// --

U8
Camd_MessageLength( U8 status )
{
	if ( ( status >= 0x80 ) && ( status < 0xf0 ) )
	{
		return ( ( ( status & 0xe0 ) == 0xc0 ) ? 2 : 3 );
	}

	switch( status )
	{
		case 0xf1:
		case 0xf3:
			return ( 2 );

		case 0xf2:
			return ( 3 );

		case 0xf6:
		case 0xf8:
		case 0xfa:
		case 0xfb:
		case 0xfc:
		case 0xfe:
		case 0xff:
			return ( 1 );

		default:
			return ( 0 );
	}
}

// --

U8
Camd_PacketLength( U8 cin )
{
	static const U8 length[] = { 0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1 };

	return ( length[cin & 15] );
}

// --

BOOL
Camd_EncodeMessage( U8 *packet, U8 cable, const U8 *message )
{
	U8 length;
	U8 cin;

	length = Camd_MessageLength( message[0] );

	if ( ! length )
	{
		return ( FALSE );
	}

	if ( message[0] < 0xf0 )
	{
		cin = message[0] >> 4;
	}
	else if ( message[0] >= 0xf8 )
	{
		cin = 15;
	}
	else
	{
		cin = ( length == 1 ) ? 5 : length;
	}

	packet[0] = ( cable << 4 ) | cin;
	packet[1] = message[0];
	packet[2] = ( length > 1 ) ? message[1] : 0;
	packet[3] = ( length > 2 ) ? message[2] : 0;

	return ( TRUE );
}

// --

U32
Camd_EncodeSysEx( U8 *packet, U8 cable, const U8 *data, U32 size )
{
	U32 length;

	length = ( size > 3 ) ? 3 : size;

	packet[0] = ( cable << 4 ) | ( ( size > 3 ) ? 4 : 4 + length );
	packet[1] = 0;
	packet[2] = 0;
	packet[3] = 0;

	memcpy( packet + 1, data, length );

	return ( length );
}

// --
