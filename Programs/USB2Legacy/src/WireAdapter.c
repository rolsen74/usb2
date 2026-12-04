
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define RPIPE_DESC 0x22
#define RPIPE_RECIPIENT 0x05
#define RPIPE_MAX_INDEX 0x0fff

// --

static U32
Word( const U8 *bytes )
{
	return ( bytes[0] | ( (U32) bytes[1] << 8 ) );
}

// --

static S32
SetAdapterFeature( struct USB2_Register *reg, const struct LegacyTarget *target, const char *action )
{
	U8 request;
	U16 feature;

	request = ! strcmp( action, "disable" ) ? REQCODE_Clear_Feature : REQCODE_Set_Feature;
	feature = ! strcmp( action, "reset" ) ? 2 : 1;

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		request, feature, target->Interface.IFC_Num, NULL, 0 ) != 0 )
	{
		fprintf( stderr, "Wire Adapter rejected %s.\n", action );

		return ( FALSE );
	}

	printf( "Wire Adapter accepted %s.\n", action );

	return ( TRUE );
}

// --

S32
Legacy_WAMP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	const U8 *desc;
	U8 reply[28];
	U32 pipes;
	U32 index;
	U32 flags;
	S32 status;
	S32 size;

	desc = target->Adapter;
	pipes = Word( desc + 6 );

	if ( ! argc )
	{
		printf( "%s Wire Adapter %X.%02X, %u %s, %u remote pipes, %u shared blocks, block-size code %u\n",
			target->Protocol == 1 ? "Host" : "Device",
			(unsigned) desc[3], (unsigned) desc[2], (unsigned) desc[4],
			target->Protocol == 1 ? "simultaneous devices" : "ports", (unsigned) pipes,
			(unsigned) Word( desc + 8 ), (unsigned) desc[10] );

		return ( TRUE );
	}

	if ( ( argc == 1 ) && ( ( ! strcmp( argv[0], "enable" ) ) ||
		( ! strcmp( argv[0], "disable" ) ) || ( ! strcmp( argv[0], "reset" ) ) ) )
	{
		return ( SetAdapterFeature( reg, target, argv[0] ) );
	}

	status = ! strcmp( argv[0], "status" );

	if ( ( status ) && ( argc == 1 ) )
	{
		size = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			REQCODE_Get_Status, 0, target->Interface.IFC_Num, reply, 4 );

		if ( size != 4 )
		{
			fputs( "Could not read Wire Adapter status.\n", stderr );

			return ( FALSE );
		}

		flags = Word( reply ) | ( Word( reply + 2 ) << 16 );

		printf( "Wire Adapter status $%08lX, %s%s\n", (unsigned long) flags,
			flags & 1 ? "enabled" : "disabled", flags & 2 ? ", resetting" : "" );

		return ( TRUE );
	}

	if ( ( argc != ( status ? 2 : 1 ) ) || ( ! pipes ) ||
		( ! Legacy_Number( argv[status ? 1 : 0], MIN( pipes - 1, RPIPE_MAX_INDEX ), &index ) ) )
	{
		return ( FALSE );
	}

	if ( status )
	{
		size = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | RPIPE_RECIPIENT,
			REQCODE_Get_Status, 0, index, reply, 1 );

		if ( size != 1 )
		{
			fputs( "Could not read remote-pipe status.\n", stderr );

			return ( FALSE );
		}

		flags = reply[0];

		printf( "Remote pipe %u status $%02X, %s, %s%s\n", (unsigned) index, (unsigned) flags,
			flags & 4 ? "configured" : "unconfigured", flags & 1 ? "idle" : "active",
			flags & 2 ? ", paused" : "" );

		return ( TRUE );
	}

	size = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | RPIPE_RECIPIENT,
		REQCODE_Get_Descriptor, RPIPE_DESC << 8, index, reply, sizeof( reply ) );

	if ( ( size != sizeof( reply ) ) || ( reply[0] != sizeof( reply ) ) ||
		( reply[1] != RPIPE_DESC ) || ( Word( reply + 2 ) != index ) )
	{
		return ( FALSE );
	}

	printf( "Remote pipe %u, %u requests, %u blocks, max packet %u, endpoint %02X, characteristics %02X\n",
		(unsigned) index, (unsigned) Word( reply + 4 ), (unsigned) Word( reply + 6 ),
		(unsigned) Word( reply + 8 ), (unsigned) reply[14], (unsigned) reply[24] );

	return ( TRUE );
}

// --
