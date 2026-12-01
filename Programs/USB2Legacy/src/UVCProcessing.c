
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "UVCControls.h"

// --

#define UVC_CONTROL_SUBCLASS 1
#define UVC_CS_INTERFACE 0x24
#define UVC_CAMERA_TERMINAL_TYPE 0x0201
#define UVC_GET_MIN 0x82
#define UVC_GET_MAX 0x83
#define UVC_GET_RES 0x84
#define UVC_GET_DEF 0x87
#define UVC_BRIGHTNESS_SELECTOR 0x0200
#define UVC_CONTRAST_SELECTOR 0x0300
#define UVC_GAIN_SELECTOR 0x0400
#define UVC_SATURATION_SELECTOR 0x0700

// --

static S32
ControlSupported( const U8 *data, U32 size, U32 id, U8 type, U8 bit )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 total;
	U32 minimum;
	U32 bitmap;
	S32 supported;

	if ( ( size < 12 ) || ( data[0] < 12 ) || ( data[0] > size ) ||
		( data[1] != UVC_CS_INTERFACE ) || ( data[2] != 1 ) || ( data[11] > data[0] - 12 ) )
	{
		return ( FALSE );
	}

	total = data[5] | ( (U32) data[6] << 8 );

	if ( ( total < data[0] ) || ( total > size ) )
	{
		return ( FALSE );
	}

	// UVC 1.1 added bmVideoStandards after iProcessing.
	minimum = ( data[3] | ( (U32) data[4] << 8 ) ) >= 0x0110 ? 10 : 9;
	bitmap = bit / 8;
	supported = FALSE;

	for ( offset = data[0]; offset + 3 <= total; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 3 ) || ( length > total - offset ) || ( desc[1] != UVC_CS_INTERFACE ) )
		{
			return ( FALSE );
		}

		// Unit and terminal IDs are unique within a VideoControl interface.
		if ( ( length >= 4 ) && ( desc[2] >= 2 ) && ( desc[2] <= 7 ) && ( desc[3] == id ) )
		{
			if ( ( supported ) || ( desc[2] != type ) )
			{
				return ( FALSE );
			}

			if ( type == UVC_INPUT_TERMINAL )
			{
				if ( ( length < 15 ) || ( ( desc[4] | ( (U32) desc[5] << 8 ) ) != UVC_CAMERA_TERMINAL_TYPE ) ||
					( desc[14] != length - 15 ) || ( bitmap >= desc[14] ) ||
					( ! ( desc[15 + bitmap] & ( 1U << ( bit % 8 ) ) ) ) )
				{
					return ( FALSE );
				}
			}
			else if ( ( length <= minimum ) || ( desc[7] > length - minimum ) ||
				( bitmap >= desc[7] ) || ( ! ( desc[8 + bitmap] & ( 1U << ( bit % 8 ) ) ) ) )
			{
				return ( FALSE );
			}

			supported = TRUE;
		}
	}

	return ( ( offset == total ) && ( supported ) );
}

// --

S32
Legacy_UVCHasControl( const struct LegacyTarget *target, U32 id, U8 type, U8 bit )
{
	const U8 *desc;
	U8 *config;
	U32 size;
	U32 offset;
	U32 length;
	S32 supported;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	supported = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( ( length >= 9 ) && ( desc[1] == DSCTYPE_Interface ) && ( desc[2] == target->Interface.IFC_Num ) &&
			( ! desc[3] ) && ( desc[5] == USBCLASS_Video ) && ( desc[6] == UVC_CONTROL_SUBCLASS ) )
		{
			supported = ControlSupported( desc + length, size - offset - length, id, type, bit );

			break;
		}
	}

	free( config );

	return ( supported );
}

// --

static S32
ReadControl( struct USB2_Register *reg, U16 index, U16 selector, U8 request, S32 *value )
{
	U8 data[2];

	if ( Legacy_Control( reg, UVC_CONTROL_IN, request, selector, index, data, sizeof( data ) ) != sizeof( data ) )
	{
		return ( FALSE );
	}

	*value = data[0] | ( (U32) data[1] << 8 );

	if ( ( selector == UVC_BRIGHTNESS_SELECTOR ) && ( *value >= 0x8000 ) )
	{
		*value -= 0x10000;
	}

	return ( TRUE );
}

// --

static S32
ShowControlInfo( struct USB2_Register *reg, U16 index, U16 selector, const char *name )
{
	S32 minimum;
	S32 maximum;
	S32 resolution;
	S32 default_value;

	if ( ( ! ReadControl( reg, index, selector, UVC_GET_MIN, &minimum ) ) ||
		( ! ReadControl( reg, index, selector, UVC_GET_MAX, &maximum ) ) ||
		( ! ReadControl( reg, index, selector, UVC_GET_RES, &resolution ) ) ||
		( ! ReadControl( reg, index, selector, UVC_GET_DEF, &default_value ) ) )
	{
		fprintf( stderr, "Could not read UVC %s limits and default.\n", name );

		return ( FALSE );
	}

	if ( ( minimum > maximum ) || ( resolution != 1 ) || ( default_value < minimum ) || ( default_value > maximum ) )
	{
		fprintf( stderr, "Invalid UVC %s limits, resolution or default.\n", name );

		return ( FALSE );
	}

	printf( "UVC interface %u, Processing Unit %u, %s minimum %d, maximum %d, resolution %d, default %d\n",
		(unsigned) index & 0xff, (unsigned) index >> 8, name, (int) minimum, (int) maximum, (int) resolution, (int) default_value );

	return ( TRUE );
}

// --

static S32
ParseControlValue( const char *text, S32 unsigned_value, S32 *value )
{
	const char *digits;
	char *end;
	long parsed;

	digits = text;

	if ( ( ! unsigned_value ) && ( ( text[0] == '-' ) || ( text[0] == '+' ) ) )
	{
		digits++;
	}

	if ( ( *digits < '0' ) || ( *digits > '9' ) )
	{
		return ( FALSE );
	}

	parsed = strtol( text, &end, 10 );

	if ( ( *end ) || ( parsed < ( unsigned_value ? 0 : -32768 ) ) || ( parsed > ( unsigned_value ? 65535 : 32767 ) ) )
	{
		return ( FALSE );
	}

	*value = parsed;

	return ( TRUE );
}

// --

static S32
SetControl( struct USB2_Register *reg, U16 index, U16 selector, const char *name, U8 info, S32 value )
{
	U8 data[2];
	U16 raw;
	S32 minimum;
	S32 maximum;
	S32 resolution;
	S32 actual;

	if ( ( ! ( info & UVC_INFO_SET ) ) || ( info & ( UVC_INFO_SET_DISABLED | UVC_INFO_ASYNC ) ) )
	{
		fprintf( stderr, "Selected UVC %s control does not allow synchronous SET requests.\n", name );

		return ( FALSE );
	}

	if ( ( ! ReadControl( reg, index, selector, UVC_GET_MIN, &minimum ) ) ||
		( ! ReadControl( reg, index, selector, UVC_GET_MAX, &maximum ) ) || ( minimum > maximum ) )
	{
		fprintf( stderr, "Could not read valid UVC %s limits.\n", name );

		return ( FALSE );
	}

	if ( ( value < minimum ) || ( value > maximum ) )
	{
		fprintf( stderr, "UVC %s must be between %d and %d for this unit.\n", name, (int) minimum, (int) maximum );

		return ( FALSE );
	}

	if ( ( selector == UVC_SATURATION_SELECTOR ) &&
		( ( ! ReadControl( reg, index, selector, UVC_GET_RES, &resolution ) ) || ( resolution != 1 ) ) )
	{
		fputs( "Could not read a valid UVC saturation resolution.\n", stderr );

		return ( FALSE );
	}

	raw = (U16) value;
	data[0] = raw;
	data[1] = raw >> 8;

	if ( Legacy_Control( reg, UVC_CONTROL_OUT, UVC_SET_CUR, selector, index, data, sizeof( data ) ) != sizeof( data ) )
	{
		fprintf( stderr, "UVC %s SET request failed. The change could not be confirmed.\n", name );

		return ( FALSE );
	}

	if ( ! ReadControl( reg, index, selector, UVC_GET_CUR, &actual ) )
	{
		fprintf( stderr, "Could not read back UVC %s. The change could not be confirmed.\n", name );

		return ( FALSE );
	}

	if ( actual != value )
	{
		fprintf( stderr, "UVC %s change could not be confirmed. Requested %d, read back %d.\n", name, (int) value, (int) actual );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

S32
Legacy_UVCProcessing( struct USB2_Register *reg, const struct LegacyTarget *target, const char *command,
	const char *unit_text, const char *set_text )
{
	const char *name;
	U32 unit;
	U16 index;
	U16 selector;
	U8 info;
	U8 bit;
	S32 contrast;
	S32 show_info;
	S32 unsigned_value;
	S32 value;

	contrast = ( ! strcmp( command, "contrast" ) ) || ( ! strcmp( command, "contrast-info" ) ) ||
		( ! strcmp( command, "set-contrast" ) );

	show_info = ! strcmp( command, contrast ? "contrast-info" : "brightness-info" );

	name = contrast ? "contrast" : "brightness";
	selector = contrast ? UVC_CONTRAST_SELECTOR : UVC_BRIGHTNESS_SELECTOR;
	bit = contrast ? 1 : 0;
	value = 0;

	if ( ( ! strcmp( command, "gain" ) ) || ( ! strcmp( command, "gain-info" ) ) ||
		( ! strcmp( command, "set-gain" ) ) )
	{
		name = "gain";
		selector = UVC_GAIN_SELECTOR;
		bit = 9;

		show_info = ! strcmp( command, "gain-info" );
	}
	else if ( ( ! strcmp( command, "saturation" ) ) || ( ! strcmp( command, "saturation-info" ) ) ||
		( ! strcmp( command, "set-saturation" ) ) )
	{
		name = "saturation";
		selector = UVC_SATURATION_SELECTOR;
		bit = 3;

		show_info = ! strcmp( command, "saturation-info" );
	}

	unsigned_value = selector != UVC_BRIGHTNESS_SELECTOR;

	if ( ( set_text ) && ( ! ParseControlValue( set_text, unsigned_value, &value ) ) )
	{
		fprintf( stderr, "UVC %s must be a decimal integer from %d to %d.\n", name,
			unsigned_value ? 0 : -32768, unsigned_value ? 65535 : 32767 );

		return ( FALSE );
	}

	if ( ( ! Legacy_Number( unit_text, 255, &unit ) ) || ( ! unit ) || ( target->Interface.IFC_Num > 255 ) )
	{
		fputs( "UVC Processing Unit ID must be an integer from 1 to 255.\n", stderr );

		return ( FALSE );
	}

	if ( ! Legacy_UVCHasControl( target, unit, UVC_PROCESSING_UNIT, bit ) )
	{
		fprintf( stderr, "Selected UVC Processing Unit does not advertise %s.\n", name );

		return ( FALSE );
	}

	index = ( unit << 8 ) | target->Interface.IFC_Num;

	if ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_INFO, selector, index, &info, 1 ) != 1 )
	{
		fprintf( stderr, "Could not read UVC %s capabilities.\n", name );

		return ( FALSE );
	}

	if ( ! ( info & UVC_INFO_GET ) )
	{
		fprintf( stderr, "Selected UVC Processing Unit does not support %s GET requests.\n", name );

		return ( FALSE );
	}

	if ( show_info )
	{
		return ( ShowControlInfo( reg, index, selector, name ) );
	}

	if ( set_text )
	{
		if ( ! SetControl( reg, index, selector, name, info, value ) )
		{
			return ( FALSE );
		}
	}
	else if ( ! ReadControl( reg, index, selector, UVC_GET_CUR, &value ) )
	{
		fprintf( stderr, "Could not read current UVC %s.\n", name );

		return ( FALSE );
	}

	printf( "UVC interface %u, Processing Unit %u, %s %d\n",
		(unsigned) target->Interface.IFC_Num, (unsigned) unit, name, (int) value );

	return ( TRUE );
}

// --
