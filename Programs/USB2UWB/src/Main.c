
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <interfaces/usb2uwb.h>

// --

static void
Show_Controller( const struct USB2_UWBInfo *info )
{
	const U8 *address;

	address = info->Address;

	printf( "%04X:%04X interface %u (function %016llX)\n",
		(unsigned) info->VendorID, (unsigned) info->ProductID, (unsigned) info->InterfaceNumber,
		(unsigned long long) info->FunctionID );

	if ( info->Flags & USB2_UWB_HAS_ADDRESS )
	{
		printf( "  MAC %02X:%02X:%02X:%02X:%02X:%02X\n",
			(unsigned) address[0], (unsigned) address[1], (unsigned) address[2],
			(unsigned) address[3], (unsigned) address[4], (unsigned) address[5] );
	}
	else
	{
		puts( "  MAC unavailable" );
	}

	if ( info->Flags & USB2_UWB_HAS_IES )
	{
		printf( "  Information elements %u bytes\n", (unsigned) info->InformationBytes );
	}
	else
	{
		puts( "  Information elements unavailable" );
	}
}

// --

static int
RunControl( struct Library *base, const struct USB2_UWBInfo *info, const char *action )
{
	struct USB2UWBControlIFace *control;

	static const U8 request[] = { 0, 18, 0, 0 };
	U8 *reply;
	U32 result;
	U32 actual;
	U32 index;

	control = (PTR) GetInterface( base, USB2_UWB_CONTROL_INTERFACE, USB2_UWB_CONTROL_VERSION, NULL );

	if ( ! control )
	{
		fputs( "Could not open the UWB control interface.\n", stderr );

		return ( RETURN_FAIL );
	}

	reply = malloc( USB2_UWB_MAX_MESSAGE );

	if ( ! reply )
	{
		DropInterface( (PTR) control );

		return ( RETURN_FAIL );
	}

	if ( ! strcmp( action, "ie" ) )
	{
		result = control->Command( info->FunctionID, info->InterfaceNumber, request,
			sizeof( request ), reply, USB2_UWB_MAX_MESSAGE, &actual, 0 );
	}
	else
	{
		result = control->ReadEvent( info->FunctionID, info->InterfaceNumber, reply,
			USB2_UWB_MAX_MESSAGE, &actual );
	}

	if ( ( result == USB2_UWB_OK ) && ( ! strcmp( action, "ie" ) ) &&
		( ( actual < 6 ) || ( reply[0] ) || ( reply[1] != 18 ) || ( reply[2] ) ) )
	{
		fputs( "The controller did not return a GET_IE confirmation.\n", stderr );
		result = USB2_UWB_IO_ERROR;
	}
	else if ( result == USB2_UWB_OK )
	{
		for ( index = 0; index < actual; index++ )
		{
			printf( "%02X%s", (unsigned) reply[index], ( index % 16 == 15 ) || ( index + 1 == actual ) ? "\n" : " " );
		}
	}
	else if ( result == USB2_UWB_NO_EVENT )
	{
		puts( "No UWB indications queued." );
	}
	else
	{
		fprintf( stderr, "UWB control operation failed (result %lu).\n", (unsigned long) result );
	}

	free( reply );

	DropInterface( (PTR) control );

	return ( result == USB2_UWB_OK ? RETURN_OK : ( result == USB2_UWB_NO_EVENT ? RETURN_WARN : RETURN_FAIL ) );
}

// --

int
main( int argc, char **argv )
{
	struct Library *base;
	struct USB2UWBIFace *uwb;
	struct USB2_UWBInfo entries[32];

	U32 count;
	U32 index;
	U32 capacity;
	unsigned long selected;
	char *end;
	int result;

	selected = 0;

	if ( argc != 1 )
	{
		if ( ( argc != 3 ) || ( ( strcmp( argv[2], "ie" ) ) && ( strcmp( argv[2], "event" ) ) ) )
		{
			fputs( "Usage: USB2UWB [INDEX ie|event]\n", stderr );

			return ( RETURN_FAIL );
		}

		selected = strtoul( argv[1], &end, 10 );

		if ( ( argv[1][0] < '0' ) || ( argv[1][0] > '9' ) || ( *end ) )
		{
			return ( RETURN_FAIL );
		}
	}

	base = OpenLibrary( USB2_UWB_DRIVER, 1 );

	if ( ! base )
	{
		base = OpenLibrary( "LIBS:USB2/" USB2_UWB_DRIVER, 1 );
	}

	if ( ! base )
	{
		fputs( "Could not open LIBS:USB2/" USB2_UWB_DRIVER ".\n", stderr );

		return ( RETURN_FAIL );
	}

	uwb = (PTR) GetInterface( base, USB2_UWB_INTERFACE, 1, NULL );

	if ( ! uwb )
	{
		CloseLibrary( base );

		fputs( "Could not open the UWB diagnostics interface.\n", stderr );

		return ( RETURN_FAIL );
	}

	capacity = sizeof( entries ) / sizeof( entries[0] );

	count = uwb->GetControllers( entries, capacity );

	if ( ! count )
	{
		puts( "No bound UWB radio controllers found." );
	}

	result = count ? RETURN_OK : RETURN_WARN;

	if ( argc == 3 )
	{
		if ( ( selected >= count ) || ( selected >= capacity ) )
		{
			fputs( "UWB controller index is out of range.\n", stderr );

			result = RETURN_FAIL;
		}
		else
		{
			result = RunControl( base, &entries[selected], argv[2] );
		}
	}
	else
	{
		for ( index = 0; ( index < count ) && ( index < capacity ); index++ )
		{
			printf( "[%lu] ", (unsigned long) index );

			Show_Controller( &entries[index] );
		}
	}

	if ( ( argc == 1 ) && ( count > capacity ) )
	{
		printf( "%lu more controllers attached.\n", (unsigned long) ( count - capacity ) );
	}

	DropInterface( (PTR) uwb );

	CloseLibrary( base );

	return ( result );
}

// --
