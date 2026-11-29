
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

struct USB2IFace *IUSB2;

static const char Version[] __attribute__((used)) = "$VER: USB2TMC 1.0 (29.11.2026)";

enum
{
	ARG_WRITE,
	ARG_QUERY,
	ARG_DEVICE,
	ARG_COUNT
};

// --

static S32
ListInstruments( void )
{
	struct USB2_Interface ifc;
	struct USB2_Device_Desc descriptor;

	U32 index;
	U8 protocol;

	for( index = 0; TMC_Find( index, & ifc, & protocol ); index++ )
	{
		if ( USB2_Attr_Get( ifc.FKT_ID, USB2Tag_Attr_DeviceDesc, & descriptor, sizeof( descriptor ) ) == sizeof( descriptor ) )
		{
			Printf( "%lu  %04lx:%04lx  interface %lu  %s\n", index,
				(U32) LE_SWAP16( descriptor.VendorID ), (U32) LE_SWAP16( descriptor.DeviceID ),
				ifc.IFC_Num, protocol ? "USB488" : "USBTMC" );
		}
		else
		{
			Printf( "%lu  interface %lu  %s\n", index, ifc.IFC_Num, protocol ? "USB488" : "USBTMC" );
		}
	}

	if ( ! index )
	{
		Printf( "No USBTMC instruments found.\n" );
	}

	return ( RETURN_OK );
}

// --

static S32
RunInstrument( U32 index, const char *text, BOOL query )
{
	struct USB2_Interface ifc;
	struct TMCDevice device;

	char command[TMC_BUFFER - TMC_HEADER];
	U32 length;
	U8 protocol;
	S32 result;

	memset( & device, 0, sizeof( device ) );

	result = RETURN_FAIL;

	length = strlen( text );

	if ( ( ! length ) || ( length >= sizeof( command ) ) )
	{
		FPrintf( ErrorOutput(), "Supply a nonempty command of at most %lu bytes.\n", (U32) sizeof( command ) - 1 );

		return ( result );
	}

	memcpy( command, text, length );

	if ( command[length - 1] != '\n' )
	{
		command[length++] = '\n';
	}

	if ( ! TMC_Find( index, & ifc, & protocol ) )
	{
		FPrintf( ErrorOutput(), "No USBTMC instrument at index %lu.\n", index );

		return ( result );
	}

	if ( ( TMC_Open( & device, & ifc ) ) && ( TMC_Write( & device, command, length ) ) &&
		( ( ! query ) || ( TMC_Read( & device, Output() ) ) ) )
	{
		result = RETURN_OK;
	}

	TMC_Close( & device );

	return ( result );
}

// --

int
main( void )
{
	struct RDArgs *args;
	struct MsgPort *port;
	struct IORequest *request;

	LONG options[ARG_COUNT];
	const char *text;
	S32 device;
	S32 error;
	S32 result;

	port = NULL;
	request = NULL;
	device = 0;
	result = RETURN_FAIL;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "WRITE/K,QUERY/K,DEVICE/K/N", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2TMC" );

		return ( result );
	}

	text = (const char *) ( options[ARG_QUERY] ? options[ARG_QUERY] : options[ARG_WRITE] );

	if ( options[ARG_DEVICE] )
	{
		device = *(LONG *) options[ARG_DEVICE];
	}

	if ( ( ( options[ARG_WRITE] ) && ( options[ARG_QUERY] ) ) ||
		( device < 0 ) || ( ( options[ARG_DEVICE] ) && ( ! text ) ) )
	{
		FPrintf( ErrorOutput(), "Use WRITE or QUERY with an optional nonnegative DEVICE index.\n" );

		goto bailout;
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
		result = text ? RunInstrument( device, text, options[ARG_QUERY] != 0 ) : ListInstruments();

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
