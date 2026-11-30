
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"
#include <devices/usb2env.h>
#include <stdio.h>

// --

U8
TMC_NextTag( struct TMCDevice *device )
{
	char name[sizeof( USB2_ENV( "USB2TMC-Tag-0000000000000000" ) )];
	U8 stored[2];
	U8 tag;
	S32 count;
	U32 flags;

	flags = GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM;

	snprintf( name, sizeof( name ), USB2_ENV( "USB2TMC-Tag-%08lx%08lx" ),
		(unsigned long) ( device->InterfaceID >> 32 ), (unsigned long) (U32) device->InterfaceID );

	count = GetVar( name, (PTR) stored, sizeof( stored ), flags );

	if ( ( count != 1 ) && ( ! USB2_EnvMissing( IDOS, count ) ) )
	{
		FPrintf( ErrorOutput(), "Could not read the USBTMC transfer tag.\n" );

		return ( 0 );
	}

	tag = count == 1 ? stored[0] + 1 : 1;

	if ( ! tag )
	{
		tag = 1;
	}

	// The interface is exclusively claimed. Reserve the tag before sending its header.
	if ( ! USB2_SetEnv( IDOS, name, (PTR) &tag, sizeof( tag ), flags ) )
	{
		FPrintf( ErrorOutput(), "Could not reserve the USBTMC transfer tag.\n" );

		return ( 0 );
	}

	return ( tag );
}

// --
