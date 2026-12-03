
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "UVCControls.h"

// --

#define UVC_EXPOSURE_SELECTOR 0x0400
#define UVC_EXPOSURE_BIT 3

// --

static S32
ReadExposure( struct USB2_Register *reg, U16 index, U8 request, U32 *value )
{
	U8 data[4];

	if ( Legacy_Control( reg, UVC_CONTROL_IN, request, UVC_EXPOSURE_SELECTOR, index, data, sizeof( data ) ) != sizeof( data ) )
	{
		return ( FALSE );
	}

	*value = (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 );

	return ( *value != 0 );
}

// --

S32
Legacy_UVCExposure( struct USB2_Register *reg, const struct LegacyTarget *target,
	const char *terminal_text, S32 show_range, const char *set_text )
{
	U32 terminal;
	U32 current;
	U32 minimum;
	U32 maximum;
	U32 step;
	U32 default_value;
	U32 wanted;
	U16 index;
	U8 info;
	U8 data[4];

	wanted = 0;

	if ( ( ! Legacy_Number( terminal_text, 255, &terminal ) ) || ( ! terminal ) ||
		( target->Interface.IFC_Num > 255 ) )
	{
		fputs( "UVC Camera Terminal ID must be an integer from 1 to 255.\n", stderr );

		return ( FALSE );
	}

	if ( ( set_text ) && ( ( ! Legacy_Number( set_text, 0xffffffffU, &wanted ) ) || ( ! wanted ) ) )
	{
		fputs( "UVC exposure must be an integer from 1 to 4294967295.\n", stderr );

		return ( FALSE );
	}

	if ( ! Legacy_UVCHasControl( target, terminal, UVC_INPUT_TERMINAL, UVC_EXPOSURE_BIT ) )
	{
		fputs( "Selected UVC Camera Terminal does not advertise absolute exposure time.\n", stderr );

		return ( FALSE );
	}

	index = ( terminal << 8 ) | target->Interface.IFC_Num;

	if ( ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_INFO, UVC_EXPOSURE_SELECTOR, index, &info, 1 ) != 1 ) ||
		( ! ( info & UVC_INFO_GET ) ) )
	{
		fputs( "Could not read UVC exposure capabilities or GET is unavailable.\n", stderr );

		return ( FALSE );
	}

	if ( ( set_text ) && ( ( ! ( info & UVC_INFO_SET ) ) || ( info & ( UVC_INFO_SET_DISABLED | UVC_INFO_ASYNC ) ) ) )
	{
		fputs( "Selected UVC exposure control does not allow synchronous SET requests.\n", stderr );

		return ( FALSE );
	}

	if ( ( ( show_range ) || ( set_text ) ) &&
		( ( ! ReadExposure( reg, index, UVC_GET_MIN, &minimum ) ) ||
		  ( ! ReadExposure( reg, index, UVC_GET_MAX, &maximum ) ) ||
		  ( ! ReadExposure( reg, index, UVC_GET_RES, &step ) ) ||
		  ( minimum > maximum ) || ( ( maximum - minimum ) % step ) ) )
	{
		fputs( "Could not read valid UVC exposure limits or resolution.\n", stderr );

		return ( FALSE );
	}

	if ( ( show_range ) && ( ! ReadExposure( reg, index, UVC_GET_DEF, &default_value ) ) )
	{
		fputs( "Could not read the UVC default exposure time.\n", stderr );

		return ( FALSE );
	}

	if ( set_text )
	{
		if ( ( wanted < minimum ) || ( wanted > maximum ) || ( ( wanted - minimum ) % step ) )
		{
			fputs( "UVC exposure does not match the device range and resolution.\n", stderr );

			return ( FALSE );
		}

		data[0] = wanted;
		data[1] = wanted >> 8;
		data[2] = wanted >> 16;
		data[3] = wanted >> 24;

		if ( Legacy_Control( reg, UVC_CONTROL_OUT, UVC_SET_CUR, UVC_EXPOSURE_SELECTOR, index, data, sizeof( data ) ) != sizeof( data ) )
		{
			fputs( "UVC exposure SET failed. The change could not be confirmed.\n", stderr );

			return ( FALSE );
		}
	}

	if ( ! ReadExposure( reg, index, UVC_GET_CUR, &current ) )
	{
		fputs( "Could not read the UVC current exposure time.\n", stderr );

		return ( FALSE );
	}

	if ( ( show_range ) && ( ( current < minimum ) || ( current > maximum ) ||
		( ( current - minimum ) % step ) || ( default_value < minimum ) ||
		( default_value > maximum ) || ( ( default_value - minimum ) % step ) ) )
	{
		fputs( "UVC current or default exposure is outside the advertised range.\n", stderr );

		return ( FALSE );
	}

	if ( ( set_text ) && ( current != wanted ) )
	{
		fprintf( stderr, "UVC exposure requested %lu, read back %lu (100 us units).\n",
			(unsigned long) wanted, (unsigned long) current );

		return ( FALSE );
	}

	printf( "UVC interface %u, Camera Terminal %u, exposure %lu (100 us units)\n",
		(unsigned) target->Interface.IFC_Num, (unsigned) terminal, (unsigned long) current );

	if ( show_range )
	{
		printf( "  Minimum %lu, maximum %lu, resolution %lu, default %lu (100 us units)\n",
			(unsigned long) minimum, (unsigned long) maximum, (unsigned long) step, (unsigned long) default_value );
	}

	return ( TRUE );
}

// --
