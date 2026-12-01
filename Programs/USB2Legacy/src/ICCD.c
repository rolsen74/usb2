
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
