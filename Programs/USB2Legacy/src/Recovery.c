
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define RECOVERY_CAPABILITIES 34
#define RECOVERY_IDENTITY 35
#define RECOVERY_STATUS 36

// --

static U16
Read16( const U8 *data )
{
	return ( (U16) data[0] | ( (U16) data[1] << 8 ) );
}

// --

static U16
ReadLimit( const struct LegacyTarget *target )
{
	U8 *config;
	const U8 *desc;
	U32 size;
	U32 offset;
	U32 length;
	U16 limit;
	S32 selected;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( 0 );
	}

	limit = 0;
	selected = FALSE;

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
			selected = ( length >= 9 ) && ( desc[2] == target->Interface.IFC_Num ) && ( ! desc[3] );
		}
		else if ( ( selected ) && ( length >= 10 ) && ( desc[1] == 0x24 ) && ( desc[2] == 1 ) )
		{
			limit = Read16( desc + 6 );

			break;
		}
	}

	free( config );

	return ( limit );
}

// --

static S32
Describe( U16 command, const U8 *data, U32 size )
{
	U32 minimum;
	U32 idx;

	if ( command == RECOVERY_CAPABILITIES )
	{
		if ( ( size != 15 ) || ( memcmp( data, "OCP RECV", 8 ) ) )
		{
			return ( FALSE );
		}

		printf( "Recovery protocol %u.%u, capabilities 0x%04X, memory regions %u\n",
			(unsigned) data[8], (unsigned) data[9], (unsigned) Read16( data + 10 ), (unsigned) data[12] );

		return ( TRUE );
	}

	minimum = command == RECOVERY_IDENTITY ? 24 : 7;

	if ( ( size < minimum ) || ( size > 255 ) ||
		( data[command == RECOVERY_IDENTITY ? 1 : 6] != size - minimum ) )
	{
		return ( FALSE );
	}

	if ( command == RECOVERY_IDENTITY )
	{
		printf( "Device identity type 0x%02X\n", (unsigned) data[0] );
	}
	else
	{
		printf( "State 0x%02X, protocol error 0x%02X, recovery reason 0x%04X, heartbeat %u\n",
			(unsigned) data[0], (unsigned) data[1], (unsigned) Read16( data + 2 ), (unsigned) Read16( data + 4 ) );
	}

	for ( idx = command == RECOVERY_IDENTITY ? 2 : minimum; idx < size; idx++ )
	{
		printf( "%02X%s", (unsigned) data[idx], idx + 1 == size ? "\n" : " " );
	}

	return ( TRUE );
}

// --

S32
Legacy_Recovery( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U8 *data;
	U16 command;
	U16 limit;
	S32 actual;
	S32 result;

	command = RECOVERY_CAPABILITIES;

	if ( argc == 1 )
	{
		if ( ! strcmp( argv[0], "identity" ) )
		{
			command = RECOVERY_IDENTITY;
		}
		else if ( ! strcmp( argv[0], "status" ) )
		{
			command = RECOVERY_STATUS;
		}
		else if ( strcmp( argv[0], "capabilities" ) )
		{
			return ( FALSE );
		}
	}
	else if ( argc )
	{
		return ( FALSE );
	}

	limit = ReadLimit( target );

	if ( limit < 24 )
	{
		return ( FALSE );
	}

	data = malloc( limit );

	if ( ! data )
	{
		return ( FALSE );
	}

	actual = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, 0,
		command, target->Interface.IFC_Num, data, limit );

	result = ( actual > 0 ) && ( Describe( command, data, actual ) );

	free( data );

	return ( result );
}

// --
