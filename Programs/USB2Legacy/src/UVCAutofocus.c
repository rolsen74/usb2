
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "UVCControls.h"

// --

#define UVC_FOCUS_AUTO_SELECTOR 0x0800
#define UVC_FOCUS_AUTO_BIT 17

// --

S32
Legacy_UVCAutofocus( struct USB2_Register *reg, const struct LegacyTarget *target,
	const char *terminal_text, const char *set_text )
{
	U32 terminal;
	U16 index;
	U8 info;
	U8 wanted;
	U8 actual;

	wanted = FALSE;

	if ( set_text )
	{
		wanted = ! strcmp( set_text, "on" );

		if ( ( ! wanted ) && ( strcmp( set_text, "off" ) ) )
		{
			fputs( "UVC autofocus must be on or off.\n", stderr );

			return ( FALSE );
		}
	}

	if ( ( ! Legacy_Number( terminal_text, 255, &terminal ) ) || ( ! terminal ) ||
		( target->Interface.IFC_Num > 255 ) )
	{
		fputs( "UVC Camera Terminal ID must be an integer from 1 to 255.\n", stderr );

		return ( FALSE );
	}

	if ( ! Legacy_UVCHasControl( target, terminal, UVC_INPUT_TERMINAL, UVC_FOCUS_AUTO_BIT ) )
	{
		fputs( "Selected UVC Camera Terminal does not advertise autofocus.\n", stderr );

		return ( FALSE );
	}

	index = ( terminal << 8 ) | target->Interface.IFC_Num;

	if ( ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_INFO, UVC_FOCUS_AUTO_SELECTOR, index, &info, 1 ) != 1 ) ||
		( ! ( info & UVC_INFO_GET ) ) )
	{
		fputs( "Could not read UVC autofocus capabilities or GET is unavailable.\n", stderr );

		return ( FALSE );
	}

	if ( set_text )
	{
		if ( ( ! ( info & UVC_INFO_SET ) ) || ( info & ( UVC_INFO_SET_DISABLED | UVC_INFO_ASYNC ) ) )
		{
			fputs( "Selected UVC autofocus control does not allow synchronous SET requests.\n", stderr );

			return ( FALSE );
		}

		if ( Legacy_Control( reg, UVC_CONTROL_OUT, UVC_SET_CUR, UVC_FOCUS_AUTO_SELECTOR, index, &wanted, 1 ) != 1 )
		{
			fputs( "UVC autofocus SET failed. The change could not be confirmed.\n", stderr );

			return ( FALSE );
		}
	}

	if ( ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_CUR, UVC_FOCUS_AUTO_SELECTOR, index, &actual, 1 ) != 1 ) ||
		( actual > 1 ) )
	{
		fputs( "Could not read the UVC autofocus state.\n", stderr );

		return ( FALSE );
	}

	if ( ( set_text ) && ( actual != wanted ) )
	{
		fprintf( stderr, "UVC autofocus requested %s, read back %s.\n", set_text, actual ? "on" : "off" );

		return ( FALSE );
	}

	printf( "UVC interface %u, Camera Terminal %u, autofocus %s\n",
		(unsigned) target->Interface.IFC_Num, (unsigned) terminal, actual ? "on" : "off" );

	return ( TRUE );
}

// --
