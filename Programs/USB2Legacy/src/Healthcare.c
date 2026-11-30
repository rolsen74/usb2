
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define PHDC_CLASS_FUNCTION 0x20
#define PHDC_GET_STATUS 0

// --

static S32
FunctionDescriptor( const struct LegacyTarget *target, U8 *code, U8 *capabilities )
{
	U8 *config;
	const U8 *desc;
	U32 size;
	U32 offset;
	U32 length;
	S32 selected;
	S32 found;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	selected = FALSE;
	found = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == target->Interface.IFC_Num ) && ( ! desc[3] ) &&
				( desc[5] == USBCLASS_Personal_Healthcase ) && ( ! desc[6] ) && ( ! desc[7] );
		}
		else if ( ( selected ) && ( desc[1] == PHDC_CLASS_FUNCTION ) && ( length >= 4 ) )
		{
			*code = desc[2];
			*capabilities = desc[3];
			found = TRUE;

			break;
		}
	}

	free( config );

	return ( found );
}

// --

S32
Legacy_Healthcare( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U8 status[2];
	U8 code;
	U8 capabilities;

	if ( ! FunctionDescriptor( target, &code, &capabilities ) )
	{
		return ( FALSE );
	}

	if ( ! argc )
	{
		if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, PHDC_GET_STATUS, 0,
			target->Interface.IFC_Num, status, sizeof( status ) ) != sizeof( status ) )
		{
			return ( FALSE );
		}

		printf( "PHDC data format %02X, capabilities %02X, pending endpoint bits %04X\n",
			code, capabilities, status[0] | ( (unsigned) status[1] << 8 ) );

		return ( TRUE );
	}

	if ( strcmp( argv[0], "exchange" ) )
	{
		return ( FALSE );
	}

	return ( Legacy_ExchangeFiles( reg, target, argc - 1, argv + 1, 0 ) );
}

// --
