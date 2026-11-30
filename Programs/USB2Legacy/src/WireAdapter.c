
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define RPIPE_DESC 0x22
#define RPIPE_RECIPIENT 0x05

// --

static U32
Word( const U8 *bytes )
{
	return ( bytes[0] | ( (U32) bytes[1] << 8 ) );
}

// --

S32
Legacy_WAMP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	const U8 *desc;
	U8 reply[28];
	U32 pipes;
	U32 index;
	S32 size;

	desc = target->Adapter;
	pipes = Word( desc + 6 );

	if ( ! argc )
	{
		printf( "Wire Adapter %X.%02X, %u ports, %u remote pipes, %u blocks per pipe, block-size code %u\n",
			(unsigned) desc[3], (unsigned) desc[2], (unsigned) desc[4], (unsigned) pipes,
			(unsigned) Word( desc + 8 ), (unsigned) desc[10] );

		return ( TRUE );
	}

	if ( ( ! pipes ) || ( ! Legacy_Number( argv[0], pipes - 1, &index ) ) )
	{
		return ( FALSE );
	}

	size = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | RPIPE_RECIPIENT,
		REQCODE_Get_Descriptor, RPIPE_DESC << 8, index, reply, sizeof( reply ) );

	if ( ( size != sizeof( reply ) ) || ( reply[0] != sizeof( reply ) ) ||
		( reply[1] != RPIPE_DESC ) || ( Word( reply + 2 ) != index ) )
	{
		return ( FALSE );
	}

	printf( "Remote pipe %u, %u requests, %u blocks, max packet %u, endpoint %02X, characteristics %02X\n",
		(unsigned) index, (unsigned) Word( reply + 4 ), (unsigned) Word( reply + 6 ),
		(unsigned) Word( reply + 8 ), (unsigned) reply[14], (unsigned) reply[24] );

	return ( TRUE );
}

// --
