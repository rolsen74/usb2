
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define UVC_CONTROL_SUBCLASS 1
#define UVC_CS_INTERFACE 0x24
#define UVC_PROCESSING_UNIT 5
#define UVC_GET_CUR 0x81
#define UVC_GET_INFO 0x86
#define UVC_BRIGHTNESS_SELECTOR 0x0200
#define UVC_CONTROL_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )

// --

static S32
ControlHasBrightness( const U8 *data, U32 size, U32 unit )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 total;
	U32 minimum;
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
		if ( ( length >= 4 ) && ( desc[2] >= 2 ) && ( desc[2] <= 7 ) && ( desc[3] == unit ) )
		{
			if ( ( supported ) || ( desc[2] != UVC_PROCESSING_UNIT ) || ( length <= minimum ) || ( ! desc[7] ) ||
				( desc[7] > length - minimum ) || ( ! ( desc[8] & 1 ) ) )
			{
				return ( FALSE );
			}

			supported = TRUE;
		}
	}

	return ( ( offset == total ) && ( supported ) );
}

// --

static S32
HasBrightness( const struct LegacyTarget *target, U32 unit )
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
			supported = ControlHasBrightness( desc + length, size - offset - length, unit );

			break;
		}
	}

	free( config );

	return ( supported );
}

// --

S32
Legacy_UVCBrightness( struct USB2_Register *reg, const struct LegacyTarget *target, const char *unit_text )
{
	U8 data[2];
	U32 unit;
	U16 index;
	S32 value;

	if ( ( ! Legacy_Number( unit_text, 255, &unit ) ) || ( ! unit ) || ( target->Interface.IFC_Num > 255 ) )
	{
		fputs( "UVC Processing Unit ID must be an integer from 1 to 255.\n", stderr );

		return ( FALSE );
	}

	if ( ! HasBrightness( target, unit ) )
	{
		fputs( "Selected UVC Processing Unit does not advertise brightness.\n", stderr );

		return ( FALSE );
	}

	index = ( unit << 8 ) | target->Interface.IFC_Num;

	if ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_INFO, UVC_BRIGHTNESS_SELECTOR, index, data, 1 ) != 1 )
	{
		fputs( "Could not read UVC brightness capabilities.\n", stderr );

		return ( FALSE );
	}

	if ( ! ( data[0] & 1 ) )
	{
		fputs( "Selected UVC Processing Unit does not support brightness GET requests.\n", stderr );

		return ( FALSE );
	}

	if ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_CUR, UVC_BRIGHTNESS_SELECTOR, index, data, sizeof( data ) ) != sizeof( data ) )
	{
		fputs( "Could not read current UVC brightness.\n", stderr );

		return ( FALSE );
	}

	value = data[0] | ( (U32) data[1] << 8 );

	if ( value >= 0x8000 )
	{
		value -= 0x10000;
	}

	printf( "UVC interface %u, Processing Unit %u, brightness %d\n",
		(unsigned) target->Interface.IFC_Num, (unsigned) unit, (int) value );

	return ( TRUE );
}

// --
