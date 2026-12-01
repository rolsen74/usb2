
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DVB.h"

// --

S32
Legacy_DVBApplicationInfo( const U8 *data, U32 size )
{
	U32 index;
	U8 byte;

	if ( ( size < 6 ) || ( data[5] != size - 6 ) )
	{
		return ( FALSE );
	}

	printf( "DVB-CI application type %02X, manufacturer ID %02X%02X, manufacturer code %02X%02X.\n",
		(unsigned) data[0], (unsigned) data[1], (unsigned) data[2], (unsigned) data[3], (unsigned) data[4] );

	fputs( "  Menu title: \"", stdout );

	for ( index = 0; index < data[5]; index++ )
	{
		byte = data[6 + index];

		if ( ( byte < 0x20 ) || ( byte >= 0x7f ) || ( byte == '"' ) || ( byte == '\\' ) )
		{
			printf( "\\x%02X", (unsigned) byte );
		}
		else
		{
			putchar( byte );
		}
	}

	puts( "\"" );

	return ( TRUE );
}

// --
