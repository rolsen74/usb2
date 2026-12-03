
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE U32
Audio_UAC3Channels( struct AudioUnit *unit, U32 size, U16 cluster )
{
	const U8 *control;

	U32 streams;
	U16 length;
	U8 data[7];

	control = Audio_ControlInterface( unit, size, &streams );

	if ( ( ! control ) || ( ! cluster ) ||
		( Audio_ControlTransfer( unit, 6, cluster, control[2], TRUE, data, sizeof( data ) ) != sizeof( data ) ) )
	{
		return ( 0 );
	}

	length = data[0] | ( (U16) data[1] << 8 );

	if ( ( length < sizeof( data ) ) || ( data[2] != 0x26 ) || ( data[3] ) ||
		( ( data[4] | ( (U16) data[5] << 8 ) ) != cluster ) )
	{
		return ( 0 );
	}

	return ( data[6] );
}

// --

SEC_CODE S32
Audio_UAC3Wake( struct AudioUnit *unit, const U8 *control, const U8 *limit, U16 terminal )
{
	const U8 *data;

	U32 members;
	U32 index;

	for( data = control + control[0]; ( data < limit ) && ( data[1] != DSCTYPE_Interface ); data += data[0] )
	{
		if ( ( data[0] < 11 ) || ( data[1] != 0x24 ) || ( data[2] != 0x10 ) )
		{
			continue;
		}

		members = data[8];

		if ( members > data[0] - 11U )
		{
			return ( FALSE );
		}

		for( index = 0; index < members; index++ )
		{
			if ( data[9 + index] == terminal )
			{
				return ( Audio_WakeDomain( unit, control[2], data[3], 0x0200, data + 4, 2 ) );
			}
		}
	}

	return ( TRUE );
}

// --
