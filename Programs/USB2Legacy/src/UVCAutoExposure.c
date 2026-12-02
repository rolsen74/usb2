
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "UVCControls.h"

// --

#define UVC_AE_MODE_SELECTOR 0x0200
#define UVC_AE_MODE_BIT 1

static const char * const ExposureModes[] = { "manual", "auto", "shutter-priority", "aperture-priority" };

// --

static const char *
ModeName( U8 value )
{
	U32 idx;

	for ( idx = 0; idx < sizeof( ExposureModes ) / sizeof( *ExposureModes ); idx++ )
	{
		if ( value == ( 1U << idx ) )
		{
			return ( ExposureModes[idx] );
		}
	}

	return ( NULL );
}

// --

S32
Legacy_UVCAutoExposure( struct USB2_Register *reg, const struct LegacyTarget *target,
	const char *terminal_text, const char *set_text )
{
	const char *current;
	const char *default_mode;
	U32 terminal;
	U32 idx;
	U16 index;
	U8 info;
	U8 supported;
	U8 value;
	U8 wanted;

	wanted = 0;

	if ( set_text )
	{
		for ( idx = 0; idx < sizeof( ExposureModes ) / sizeof( *ExposureModes ); idx++ )
		{
			if ( ! strcmp( set_text, ExposureModes[idx] ) )
			{
				wanted = 1U << idx;
				break;
			}
		}

		if ( ! wanted )
		{
			fputs( "Choose manual, auto, shutter-priority, or aperture-priority.\n", stderr );

			return ( FALSE );
		}
	}

	if ( ( ! Legacy_Number( terminal_text, 255, &terminal ) ) || ( ! terminal ) ||
		( target->Interface.IFC_Num > 255 ) )
	{
		fputs( "UVC Camera Terminal ID must be an integer from 1 to 255.\n", stderr );

		return ( FALSE );
	}

	if ( ! Legacy_UVCHasControl( target, terminal, UVC_INPUT_TERMINAL, UVC_AE_MODE_BIT ) )
	{
		fputs( "Selected UVC Camera Terminal does not advertise auto-exposure mode.\n", stderr );

		return ( FALSE );
	}

	index = ( terminal << 8 ) | target->Interface.IFC_Num;

	if ( ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_INFO, UVC_AE_MODE_SELECTOR, index, &info, 1 ) != 1 ) ||
		( ! ( info & UVC_INFO_GET ) ) ||
		( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_RES, UVC_AE_MODE_SELECTOR, index, &supported, 1 ) != 1 ) ||
		( ! supported ) || ( supported & 0xf0 ) )
	{
		fputs( "Could not read valid UVC exposure mode capabilities.\n", stderr );

		return ( FALSE );
	}

	if ( wanted )
	{
		if ( ( ! ( supported & wanted ) ) || ( ! ( info & UVC_INFO_SET ) ) ||
			( info & ( UVC_INFO_SET_DISABLED | UVC_INFO_ASYNC ) ) )
		{
			fputs( "Selected UVC exposure mode is unavailable for synchronous SET.\n", stderr );

			return ( FALSE );
		}

		value = wanted;

		if ( Legacy_Control( reg, UVC_CONTROL_OUT, UVC_SET_CUR, UVC_AE_MODE_SELECTOR, index, &value, 1 ) != 1 )
		{
			fputs( "UVC exposure mode SET failed. The change could not be confirmed.\n", stderr );

			return ( FALSE );
		}
	}

	if ( ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_CUR, UVC_AE_MODE_SELECTOR, index, &value, 1 ) != 1 ) ||
		( ! ( current = ModeName( value ) ) ) || ( ! ( value & supported ) ) )
	{
		fputs( "Could not read a valid UVC current exposure mode.\n", stderr );

		return ( FALSE );
	}

	if ( wanted )
	{
		if ( value != wanted )
		{
			fprintf( stderr, "UVC exposure mode requested %s, read back %s.\n", set_text, current );

			return ( FALSE );
		}

		printf( "UVC exposure mode %s\n", current );

		return ( TRUE );
	}

	if ( ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_DEF, UVC_AE_MODE_SELECTOR, index, &value, 1 ) != 1 ) ||
		( ! ( default_mode = ModeName( value ) ) ) || ( ! ( value & supported ) ) )
	{
		fputs( "Could not read a valid UVC default exposure mode.\n", stderr );

		return ( FALSE );
	}

	printf( "UVC Camera Terminal %u, exposure mode %s, default %s\n", (unsigned) terminal, current, default_mode );

	fputs( "Supported modes", stdout );

	for ( idx = 0; idx < sizeof( ExposureModes ) / sizeof( *ExposureModes ); idx++ )
	{
		if ( supported & ( 1U << idx ) )
		{
			printf( " %s", ExposureModes[idx] );
		}
	}

	putchar( '\n' );

	return ( TRUE );
}

// --
