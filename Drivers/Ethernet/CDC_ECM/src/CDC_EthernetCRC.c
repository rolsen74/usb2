
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

U32
CDC_EthernetCRC( const U8 *buffer, U32 length )
{
	U32 crc;
	U32 bit;

	crc = 0xffffffffU;

	while( length-- )
	{
		crc ^= *buffer++;

		for( bit = 0; bit < 8; bit++ )
		{
			crc = ( crc >> 1 ) ^ ( ( crc & 1 ) ? 0xedb88320U : 0 );
		}
	}

	return ( ~crc );
}

// --
