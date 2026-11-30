
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <stdio.h>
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

int
main( void )
{
	struct Library *base;
	struct USB2UWBIFace *uwb;
	struct USB2_UWBInfo entries[32];

	U32 count;
	U32 index;
	U32 capacity;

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

	for ( index = 0; ( index < count ) && ( index < capacity ); index++ )
	{
		Show_Controller( &entries[index] );
	}

	if ( count > capacity )
	{
		printf( "%lu more controllers attached.\n", (unsigned long) ( count - capacity ) );
	}

	DropInterface( (PTR) uwb );

	CloseLibrary( base );

	return ( count ? RETURN_OK : RETURN_WARN );
}

// --
