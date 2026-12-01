
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"
#include <stdlib.h>
#include <string.h>

// --

struct USB2IFace *IUSB2;

static const char Version[] __attribute__((used)) = "$VER: USB2MIDI 1.0 (29.11.2026)";

enum
{
	ARG_SEND,
	ARG_RECEIVE,
	ARG_DEVICE,
	ARG_UMP,
	ARG_GROUPS,
	ARG_ENDPOINT,
	ARG_COUNT
};

// --

static S32
ListInterfaces( U8 version )
{
	struct USB2_Interface ifc;
	struct USB2_Device_Desc descriptor;

	U32 index;
	U8 alt;

	for( index = 0; MIDI_Find( index, & ifc, version, & alt ); index++ )
	{
		if ( USB2_Attr_Get( ifc.FKT_ID, USB2Tag_Attr_DeviceDesc, & descriptor, sizeof( descriptor ) ) == sizeof( descriptor ) )
		{
			Printf( "%lu  %04lx:%04lx  interface %lu\n", index,
				(U32) LE_SWAP16( descriptor.VendorID ), (U32) LE_SWAP16( descriptor.DeviceID ),
				ifc.IFC_Num );
		}
		else
		{
			Printf( "%lu  interface %lu\n", index, ifc.IFC_Num );
		}
	}

	if ( ! index )
	{
		Printf( "No USB MIDI %lu.0 streaming interfaces found.\n", (U32) version );
	}

	return ( RETURN_OK );
}

// --

int
main( void )
{
	struct RDArgs *args;
	struct MsgPort *port;
	struct IORequest *request;
	struct USB2_Interface ifc;

	LONG options[ARG_COUNT];
	U8 buffer[MIDI_BUFFER];
	U32 size;
	U8 version;
	U8 alt;
	const char *text;
	const char *address;
	char *end;
	U32 endpoint;
	S32 device;
	S32 error;
	S32 result;

	port = NULL;
	request = NULL;
	device = 0;
	result = RETURN_FAIL;
	size = 0;
	endpoint = 0;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "SEND/K,RECEIVE/S,DEVICE/K/N,UMP/S,GROUPS/S,ENDPOINT/K", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2MIDI" );

		return ( result );
	}

	text = (const char *) options[ARG_SEND];
	address = (const char *) options[ARG_ENDPOINT];
	version = options[ARG_UMP] ? 2 : 1;

	if ( options[ARG_DEVICE] )
	{
		device = *(LONG *) options[ARG_DEVICE];
	}

	if ( ( options[ARG_GROUPS] ) &&
		( ( ! options[ARG_UMP] ) || ( text ) || ( options[ARG_RECEIVE] ) || ( address ) || ( device < 0 ) ) )
	{
		FPrintf( ErrorOutput(), "Use UMP GROUPS with an optional nonnegative DEVICE index.\n" );

		goto bailout;
	}

	if ( address )
	{
		endpoint = strtoul( address, &end, 16 );

		if ( ( version != 2 ) || ( ( ! text ) && ( ! options[ARG_RECEIVE] ) ) ||
			( strlen( address ) != 4 ) || ( address[0] != '0' ) ||
			( ( address[1] != 'x' ) && ( address[1] != 'X' ) ) || ( *end ) ||
			( endpoint & ~0x8fU ) || ( ! ( endpoint & 15 ) ) ||
			( ( endpoint & EPADR_Dir_In ) != ( text ? 0 : EPADR_Dir_In ) ) )
		{
			FPrintf( ErrorOutput(), "Use ENDPOINT=0xNN with UMP SEND for OUT or UMP RECEIVE for IN.\n" );

			goto bailout;
		}
	}

	if ( ( ( text ) && ( options[ARG_RECEIVE] ) ) ||
		( device < 0 ) || ( ( options[ARG_DEVICE] ) && ( ! text ) && ( ! options[ARG_RECEIVE] ) && ( ! options[ARG_GROUPS] ) ) )
	{
		FPrintf( ErrorOutput(), "Use SEND or RECEIVE with an optional nonnegative DEVICE index.\n" );

		goto bailout;
	}

	if ( text )
	{
		size = MIDI_Parse( text, buffer, sizeof( buffer ), version );

		if ( ! size )
		{
			FPrintf( ErrorOutput(), "SEND expects complete %s packets in hex.\n",
				version == 2 ? "UMP" : "USB MIDI 1.0" );

			goto bailout;
		}
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto bailout;
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! request )
	{
		goto bailout;
	}

	error = OpenDevice( "usb2.device", 0, request, 0 );

	if ( error )
	{
		FPrintf( ErrorOutput(), "Could not open usb2.device (%ld).\n", error );

		goto bailout;
	}

	IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

	if ( IUSB2 )
	{
		if ( ( ! text ) && ( ! options[ARG_RECEIVE] ) && ( ! options[ARG_GROUPS] ) )
		{
			result = ListInterfaces( version );
		}
		else if ( MIDI_Find( device, & ifc, version, & alt ) )
		{
			result = options[ARG_GROUPS] ? MIDI_Groups( & ifc, alt ) :
				MIDI_Run( & ifc, text ? buffer : NULL, size, version, alt, endpoint );
		}
		else
		{
			FPrintf( ErrorOutput(), "No USB MIDI %lu.0 interface at index %ld.\n", (U32) version, device );
		}

		DropInterface( (PTR) IUSB2 );
	}
	else
	{
		FPrintf( ErrorOutput(), "Could not open the usb2.device main interface.\n" );
	}

	CloseDevice( request );

bailout:
	FreeSysObject( ASOT_IOREQUEST, request );

	FreeSysObject( ASOT_PORT, port );

	FreeArgs( args );

	return ( result );
}

// --
