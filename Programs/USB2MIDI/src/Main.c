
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

static const char Version[] __attribute__((used)) = "$VER: USB2MIDI 1.6 (2.12.2026)";

enum
{
	ARG_SEND,
	ARG_RECEIVE,
	ARG_DEVICE,
	ARG_UMP,
	ARG_GROUPS,
	ARG_ENDPOINT,
	ARG_INFO,
	ARG_NAME,
	ARG_IDENTITY,
	ARG_PRODUCT_ID,
	ARG_STREAM_CONFIG,
	ARG_FUNCTION_BLOCK,
	ARG_FUNCTION_BLOCK_NAME,
	ARG_OUT_ENDPOINT,
	ARG_IN_ENDPOINT,
	ARG_ALTERNATE,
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

static U8
EndpointAddress( const char *address, U8 direction )
{
	char *end;

	U32 number;

	if ( ( ! address ) || ( strlen( address ) != 4 ) || ( address[0] != '0' ) ||
		( ( address[1] != 'x' ) && ( address[1] != 'X' ) ) )
	{
		return ( 0 );
	}

	number = strtoul( address, &end, 16 );

	if ( ( *end ) || ( number & ~0x8fU ) || ( ! ( number & 15 ) ) || ( ( number & EPADR_Dir_In ) != direction ) )
	{
		return ( 0 );
	}

	return ( number );
}

// --

int
main( void )
{
	struct RDArgs *args;
	struct MsgPort *port;
	struct IORequest *request;
	struct USB2_Interface ifc;
	enum MIDIDiscovery discover;

	LONG options[ARG_COUNT];
	U8 buffer[MIDI_BUFFER];
	U32 size;
	U8 version;
	U8 alt;
	const char *text;
	const char *address;
	U8 endpoint;
	U32 discovery_count;
	U8 out;
	U8 in;
	S32 device;
	S32 alternate;
	S32 block;
	S32 error;
	S32 result;

	port = NULL;
	request = NULL;
	device = 0;
	alternate = -1;
	block = 0;
	result = RETURN_FAIL;
	size = 0;
	endpoint = 0;
	out = 0;
	in = 0;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "SEND/K,RECEIVE/S,DEVICE/K/N,UMP/S,GROUPS/S,ENDPOINT/K,INFO/S,NAME/S,IDENTITY/S,PRODUCTID/S,STREAMCONFIG/S,FUNCTIONBLOCK/K/N,FUNCTIONBLOCKNAME/K/N,OUTENDPOINT/K,INENDPOINT/K,ALTERNATE/K/N", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2MIDI" );

		return ( result );
	}

	text = (const char *) options[ARG_SEND];
	address = (const char *) options[ARG_ENDPOINT];
	version = options[ARG_UMP] ? 2 : 1;
	discovery_count = ( options[ARG_INFO] != 0 ) + ( options[ARG_NAME] != 0 ) + ( options[ARG_IDENTITY] != 0 ) +
		( options[ARG_PRODUCT_ID] != 0 ) + ( options[ARG_STREAM_CONFIG] != 0 ) + ( options[ARG_FUNCTION_BLOCK] != 0 ) +
		( options[ARG_FUNCTION_BLOCK_NAME] != 0 );
	discover = options[ARG_INFO] ? MIDI_DISCOVER_INFO :
		options[ARG_IDENTITY] ? MIDI_DISCOVER_IDENTITY :
		options[ARG_PRODUCT_ID] ? MIDI_DISCOVER_PRODUCT_ID :
		options[ARG_STREAM_CONFIG] ? MIDI_DISCOVER_STREAM_CONFIG :
		options[ARG_FUNCTION_BLOCK] ? MIDI_DISCOVER_FUNCTION_BLOCK :
		options[ARG_FUNCTION_BLOCK_NAME] ? MIDI_DISCOVER_FUNCTION_BLOCK_NAME :
		options[ARG_NAME] ? MIDI_DISCOVER_NAME : MIDI_DISCOVER_NONE;

	if ( ( options[ARG_FUNCTION_BLOCK] ) || ( options[ARG_FUNCTION_BLOCK_NAME] ) )
	{
		block = *(LONG *) ( options[ARG_FUNCTION_BLOCK] ? options[ARG_FUNCTION_BLOCK] : options[ARG_FUNCTION_BLOCK_NAME] );

		if ( ( block < 0 ) || ( block > 31 ) )
		{
			FPrintf( ErrorOutput(), "Use a Function Block number from 0 to 31.\n" );

			goto bailout;
		}
	}

	if ( options[ARG_DEVICE] )
	{
		device = *(LONG *) options[ARG_DEVICE];
	}

	if ( options[ARG_ALTERNATE] )
	{
		alternate = *(LONG *) options[ARG_ALTERNATE];

		if ( ( ( ! options[ARG_GROUPS] ) && ( ! discover ) ) || ( alternate < 0 ) || ( alternate > 255 ) )
		{
			FPrintf( ErrorOutput(), "Use ALTERNATE=0-255 with UMP GROUPS, UMP INFO, UMP NAME, UMP IDENTITY, UMP PRODUCTID, UMP STREAMCONFIG or UMP FUNCTIONBLOCK=0-31 or UMP FUNCTIONBLOCKNAME=0-31.\n" );

			goto bailout;
		}
	}

	if ( ( options[ARG_GROUPS] ) &&
		( ( ! options[ARG_UMP] ) || ( text ) || ( options[ARG_RECEIVE] ) || ( address ) || ( device < 0 ) ) )
	{
		FPrintf( ErrorOutput(), "Use UMP GROUPS with an optional nonnegative DEVICE index.\n" );

		goto bailout;
	}

	if ( ( discover ) || ( options[ARG_OUT_ENDPOINT] ) || ( options[ARG_IN_ENDPOINT] ) )
	{
		out = EndpointAddress( (const char *) options[ARG_OUT_ENDPOINT], EPADR_Dir_Out );

		in = EndpointAddress( (const char *) options[ARG_IN_ENDPOINT], EPADR_Dir_In );

		if ( ( ! discover ) || ( discovery_count != 1 ) || ( version != 2 ) || ( ! out ) || ( ! in ) ||
			( text ) || ( options[ARG_RECEIVE] ) || ( options[ARG_GROUPS] ) || ( address ) )
		{
			FPrintf( ErrorOutput(), "Use UMP INFO, UMP NAME, UMP IDENTITY, UMP PRODUCTID, UMP STREAMCONFIG or UMP FUNCTIONBLOCK=0-31 or UMP FUNCTIONBLOCKNAME=0-31 with OUTENDPOINT=0xNN and INENDPOINT=0xNN.\n" );

			goto bailout;
		}
	}

	if ( address )
	{
		endpoint = EndpointAddress( address, text ? EPADR_Dir_Out : EPADR_Dir_In );

		if ( ( version != 2 ) || ( ( ! text ) && ( ! options[ARG_RECEIVE] ) ) || ( ! endpoint ) )
		{
			FPrintf( ErrorOutput(), "Use ENDPOINT=0xNN with UMP SEND for OUT or UMP RECEIVE for IN.\n" );

			goto bailout;
		}
	}

	if ( ( ( text ) && ( options[ARG_RECEIVE] ) ) || ( device < 0 ) ||
		( ( options[ARG_DEVICE] ) && ( ! text ) && ( ! options[ARG_RECEIVE] ) && ( ! options[ARG_GROUPS] ) && ( ! discover ) ) )
	{
		FPrintf( ErrorOutput(), "Use SEND, RECEIVE, UMP GROUPS, UMP INFO, UMP NAME, UMP IDENTITY, UMP PRODUCTID, UMP STREAMCONFIG or UMP FUNCTIONBLOCK=0-31 or UMP FUNCTIONBLOCKNAME=0-31 with an optional nonnegative DEVICE index.\n" );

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
		if ( ( ! text ) && ( ! options[ARG_RECEIVE] ) && ( ! options[ARG_GROUPS] ) && ( ! discover ) )
		{
			result = ListInterfaces( version );
		}
		else if ( MIDI_Find( device, & ifc, version, & alt ) )
		{
			if ( alternate >= 0 )
			{
				alt = alternate;
			}

			if ( discover )
			{
				result = MIDI_EndpointDiscover( &ifc, alt, out, in, discover, block );
			}
			else
			{
				result = options[ARG_GROUPS] ? MIDI_Groups( &ifc, alt ) :
					MIDI_Run( &ifc, text ? buffer : NULL, size, version, alt, endpoint );
			}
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
