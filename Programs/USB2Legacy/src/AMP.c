
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define AMP_INFO_OPCODE 0x1409
#define AMP_INFO_EVENT_SIZE 36

// --

static S32
ReadInfo( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number )
{
	U8 command[3];
	U8 event[257];
	U32 idx;
	S32 actual;

	command[0] = AMP_INFO_OPCODE & 0xff;
	command[1] = AMP_INFO_OPCODE >> 8;
	command[2] = 0;

	if ( Legacy_Control( reg, REQTYPE_Class | REQTYPE_Interface, 0x2b, 0, number,
		command, sizeof( command ) ) != sizeof( command ) )
	{
		return ( FALSE );
	}

	for ( idx = 0; idx < 4; idx++ )
	{
		actual = Legacy_InterruptRead( events, event, sizeof( event ) );

		if ( ( actual < 2 ) || ( actual != (S32) event[1] + 2 ) )
		{
			return ( FALSE );
		}

		if ( ( actual < 6 ) || ( event[0] != 0x0e ) ||
			( event[3] != command[0] ) || ( event[4] != command[1] ) )
		{
			continue;
		}

		if ( ( event[5] ) || ( actual != AMP_INFO_EVENT_SIZE ) )
		{
			fprintf( stderr, "Read Local AMP Info failed (HCI status 0x%02X).\n", (unsigned) event[5] );

			return ( FALSE );
		}

		printf( "AMP status 0x%02X, controller type 0x%02X, PAL capabilities 0x%02X%02X\n",
			(unsigned) event[6], (unsigned) event[23], (unsigned) event[25], (unsigned) event[24] );

		return ( TRUE );
	}

	return ( FALSE );
}

// --

S32
Legacy_AMP( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	struct USB2_EPResource *events;

	S32 result;

	events = Legacy_InterruptInput( reg, target );

	if ( ! events )
	{
		return ( FALSE );
	}

	result = ReadInfo( reg, events, target->Interface.IFC_Num );

	USB2_EPRes_Release( events );

	return ( result );
}

// --
