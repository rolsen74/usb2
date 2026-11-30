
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

#define TMC_STATE_NAME_SIZE sizeof( USB2_ENV( "USB2TMC-STag-0000000000000000" ) )
#define TMC_STATE_FLAGS ( GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM )

static void
StateName( struct TMCDevice *device, char *name, const char *kind )
{
	snprintf( name, TMC_STATE_NAME_SIZE, USB2_ENV( "USB2TMC-%s-%08lx%08lx" ), kind,
		(unsigned long) ( device->InterfaceID >> 32 ), (unsigned long) (U32) device->InterfaceID );
}

// --

static U8
ReserveTag( struct TMCDevice *device, const char *kind, U8 first, U8 last )
{
	char name[TMC_STATE_NAME_SIZE];
	U8 stored[2];
	U8 tag;
	S32 count;

	StateName( device, name, kind );

	count = GetVar( name, (PTR) stored, sizeof( stored ), TMC_STATE_FLAGS );

	if ( ( count != 1 ) && ( ! USB2_EnvMissing( IDOS, count ) ) )
	{
		FPrintf( ErrorOutput(), "Could not read the USBTMC %s state.\n", kind );

		return ( 0 );
	}

	tag = ( count == 1 ) && ( stored[0] >= first ) && ( stored[0] < last ) ? stored[0] + 1 : first;

	// The interface is exclusively claimed. Reserve the tag before submitting the request.
	if ( ! USB2_SetEnv( IDOS, name, (PTR) &tag, sizeof( tag ), TMC_STATE_FLAGS ) )
	{
		FPrintf( ErrorOutput(), "Could not reserve a USBTMC %s.\n", kind );

		return ( 0 );
	}

	return ( tag );
}

// --

U8
TMC_NextTag( struct TMCDevice *device )
{
	return ( ReserveTag( device, "Tag", 1, 255 ) );
}

// --

U8
TMC488_NextStatusTag( struct TMCDevice *device )
{
	return ( ReserveTag( device, "STag", 2, 127 ) );
}

// --

BOOL
TMC488_LoadVendorState( struct TMCDevice *device )
{
	char name[TMC_STATE_NAME_SIZE];
	U8 stored[2];
	S32 count;

	StateName( device, name, "IRQ" );

	count = GetVar( name, (PTR) stored, sizeof( stored ), TMC_STATE_FLAGS );

	if ( ( ( count != 1 ) || ( stored[0] > 1 ) ) && ( ! USB2_EnvMissing( IDOS, count ) ) )
	{
		FPrintf( ErrorOutput(), "Could not read the USB488 vendor notification state.\n" );

		return ( FALSE );
	}

	device->VendorPending = ( count == 1 ) && ( stored[0] != 0 );

	return ( TRUE );
}

// --

BOOL
TMC488_SaveVendorState( struct TMCDevice *device, BOOL pending )
{
	char name[TMC_STATE_NAME_SIZE];
	U8 stored;

	if ( device->VendorPending == pending )
	{
		return ( TRUE );
	}

	StateName( device, name, "IRQ" );

	stored = pending ? 1 : 0;

	if ( ! USB2_SetEnv( IDOS, name, (PTR) &stored, sizeof( stored ), TMC_STATE_FLAGS ) )
	{
		FPrintf( ErrorOutput(), "Could not store the USB488 vendor notification state.\n" );

		return ( FALSE );
	}

	device->VendorPending = pending;

	return ( TRUE );
}

// --
