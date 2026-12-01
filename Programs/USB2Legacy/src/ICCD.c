
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

S32
Legacy_ICCDStatus( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	const char *state;
	U8 status;

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0xa0, 0, target->Interface.IFC_Num, &status, 1 ) != 1 )
	{
		return ( FALSE );
	}

	state = NULL;

	if ( status == 0x00 )
	{
		state = "ready for command";
	}
	else if ( status == 0x20 )
	{
		state = "ready to send status words only";
	}
	else if ( status == 0x80 )
	{
		state = "mute";
	}
	else if ( ( status >= 0x10 ) && ( status <= 0x13 ) )
	{
		state = "context-dependent transfer status";
	}

	printf( "ICC status 0x%02X", (unsigned) status );

	if ( ( status & 0xf0 ) == 0x40 )
	{
		printf( " (busy, counter %u)", (unsigned) ( status & 0x0f ) );
	}
	else if ( state )
	{
		printf( " (%s)", state );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

S32
Legacy_ICCDPowerOffStatus( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	static const char * const states[] = { "active", "inactive", "virtually absent" };

	U8 reply[3];
	U8 state;
	U8 outcome;

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x63, 0, target->Interface.IFC_Num, NULL, 0 ) != 0 )
	{
		fputs( "ICCD Version B power-off could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x81, 0, target->Interface.IFC_Num, reply, sizeof( reply ) ) != sizeof( reply ) )
	{
		fputs( "ICCD Version B power-off sent, but slot status could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	state = reply[0] & 3;
	outcome = reply[0] >> 6;

	if ( ( state >= sizeof( states ) / sizeof( *states ) ) || ( outcome > 1 ) || ( reply[0] & 0x3c ) ||
		( reply[2] ) || ( ( ! outcome ) && ( reply[1] ) ) )
	{
		fputs( "ICCD Version B power-off sent, but the slot status reply is malformed.\n", stderr );

		return ( FALSE );
	}

	printf( "ICC %s, power-off %s (status 0x%02X, error 0x%02X)\n", states[state],
		outcome ? "failed" : "completed", (unsigned) reply[0], (unsigned) reply[1] );

	return ( ! outcome );
}

// --
