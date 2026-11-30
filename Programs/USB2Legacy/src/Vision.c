
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "Vision.h"

#include <errno.h>

// --

enum VisionCommand
{
	VISION_INVALID,
	VISION_VERSION,
	VISION_FILE_READ,
	VISION_FILE_WRITE,
	VISION_STACK_READ,
	VISION_STACK_WRITE
};

// --

S32
Legacy_VisionAddress( const char *text, U64 *address )
{
	char *end;

	if ( ( text[0] < '0' ) || ( text[0] > '9' ) )
	{
		return ( FALSE );
	}

	errno = 0;

	*address = strtoull( text, &end, ( text[0] == '0' && ( text[1] == 'x' || text[1] == 'X' ) ) ? 16 : 10 );

	return ( ( ! errno ) && ( ! *end ) );
}

// --

static enum VisionCommand
Command( int argc, char **argv )
{
	if ( ! argc )
	{
		return ( VISION_VERSION );
	}

	if ( ( argc == 4 ) && ( ! strcmp( argv[0], "read" ) ) )
	{
		return ( VISION_FILE_READ );
	}

	if ( ( argc == 3 ) && ( ! strcmp( argv[0], "write" ) ) )
	{
		return ( VISION_FILE_WRITE );
	}

	if ( ( argc >= 6 ) && ( ! ( argc & 1 ) ) && ( ! strcmp( argv[0], "read-stack" ) ) )
	{
		return ( VISION_STACK_READ );
	}

	if ( ( argc >= 5 ) && ( argc & 1 ) && ( ! strcmp( argv[0], "write-stack" ) ) )
	{
		return ( VISION_STACK_WRITE );
	}

	return ( VISION_INVALID );
}

// --

static S32
Run( struct VisionControl *control, enum VisionCommand command, int argc, char **argv )
{
	if ( command == VISION_VERSION )
	{
		printf( "GenCP version %u.%u\n", (unsigned) ( control->Version >> 16 ), (unsigned) ( control->Version & 0xffff ) );

		return ( TRUE );
	}

	if ( command == VISION_FILE_READ )
	{
		return ( Legacy_VisionReadFile( control, argv + 1 ) );
	}

	if ( command == VISION_FILE_WRITE )
	{
		return ( Legacy_VisionWrite( control, 1, argv + 1, FALSE ) );
	}

	if ( ! ( control->Capabilities & VISION_CAP_STACKED ) )
	{
		fputs( "The camera does not advertise GenCP stacked commands.\n", stderr );

		return ( FALSE );
	}

	return ( command == VISION_STACK_READ ? Legacy_VisionReadStack( control, ( argc - 2 ) / 2, argv[1], argv + 2 ) :
		Legacy_VisionWrite( control, ( argc - 1 ) / 2, argv + 1, TRUE ) );
}

// --

S32
Legacy_Vision( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct VisionControl control;
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;
	enum VisionCommand command;

	U32 number;
	S32 result;

	command = Command( argc, argv );

	if ( command == VISION_INVALID )
	{
		fputs( "GenCP syntax requires read, write, read-stack, or write-stack with their file and register arguments.\n", stderr );

		return ( FALSE );
	}

	number = target->Interface.IFC_Num;
	result = FALSE;

	out = Legacy_BulkEndpoint( reg, number, target->Outputs[0] );

	if ( ! out )
	{
		return ( FALSE );
	}

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( in )
	{
		if ( Legacy_VisionOpen( &control, in, out, command != VISION_VERSION ) )
		{
			result = Run( &control, command, argc, argv );
		}

		USB2_EPRes_Release( in );
	}

	USB2_EPRes_Release( out );

	return ( result );
}

// --
