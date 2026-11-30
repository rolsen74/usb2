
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

static const char Version[] __attribute__((used)) = "$VER: USB2TMC 1.1 (30.11.2026)";

enum
{
	ARG_WRITE,
	ARG_QUERY,
	ARG_READ,
	ARG_CLEAR,
	ARG_IDENTIFY,
	ARG_CAPABILITIES,
	ARG_OPERATION_COUNT,
	ARG_DEVICE = ARG_OPERATION_COUNT,
	ARG_TERMCHAR,
	ARG_COUNT
};

// --

static S32
ListInstruments( void )
{
	struct TMCTarget target;
	struct USB2_Device_Desc descriptor;

	U32 index;

	for( index = 0; TMC_Find( index, &target ); index++ )
	{
		if ( USB2_Attr_Get( target.Interface.FKT_ID, USB2Tag_Attr_DeviceDesc, & descriptor, sizeof( descriptor ) ) == sizeof( descriptor ) )
		{
			Printf( "%lu  %04lx:%04lx  interface %lu  %s\n", index,
				(U32) LE_SWAP16( descriptor.VendorID ), (U32) LE_SWAP16( descriptor.DeviceID ),
				target.Interface.IFC_Num, target.Protocol ? "USB488" : "USBTMC" );
		}
		else
		{
			Printf( "%lu  interface %lu  %s\n", index, target.Interface.IFC_Num, target.Protocol ? "USB488" : "USBTMC" );
		}
	}

	if ( ! index )
	{
		Printf( "No USBTMC instruments found.\n" );
	}

	return ( RETURN_OK );
}

// --

static BOOL
SendCommand( struct TMCDevice *device, const char *text )
{
	char command[TMC_BUFFER - TMC_HEADER];
	U32 length;

	length = strlen( text );

	if ( ( ! length ) || ( length >= sizeof( command ) ) )
	{
		FPrintf( ErrorOutput(), "Supply a nonempty command of at most %lu bytes.\n", (U32) sizeof( command ) - 1 );

		return ( FALSE );
	}

	memcpy( command, text, length );

	if ( command[length - 1] != '\n' )
	{
		command[length++] = '\n';
	}

	return ( TMC_Write( device, command, length ) );
}

// --

static BOOL
RunOperation( struct TMCDevice *device, U32 operation, const char *text, S32 termchar )
{
	if ( operation == ARG_CLEAR )
	{
		return ( TMC_Clear( device ) );
	}

	if ( operation == ARG_IDENTIFY )
	{
		return ( TMC_Identify( device ) );
	}

	if ( operation == ARG_CAPABILITIES )
	{
		Printf( "USBTMC interface capabilities $%02lx, device capabilities $%02lx\n",
			(U32) device->InterfaceCaps, (U32) device->DeviceCaps );

		return ( TRUE );
	}

	if ( ( operation != ARG_READ ) && ( device->InterfaceCaps & TMC_TALK_ONLY ) )
	{
		FPrintf( ErrorOutput(), "The instrument is talk-only. Use READ.\n" );

		return ( FALSE );
	}

	if ( ( operation != ARG_WRITE ) && ( device->InterfaceCaps & TMC_LISTEN_ONLY ) )
	{
		FPrintf( ErrorOutput(), "The instrument is listen-only. Use WRITE.\n" );

		return ( FALSE );
	}

	if ( ( termchar != TMC_NO_TERMCHAR ) && ( ! ( device->DeviceCaps & TMC_CAN_TERMCHAR ) ) )
	{
		FPrintf( ErrorOutput(), "The instrument does not support a termination character.\n" );

		return ( FALSE );
	}

	if ( ( operation != ARG_READ ) && ( ! SendCommand( device, text ) ) )
	{
		return ( FALSE );
	}

	return ( operation == ARG_WRITE || TMC_Read( device, Output(), termchar ) );
}

// --

static S32
RunInstrument( U32 index, U32 operation, const char *text, S32 termchar )
{
	struct TMCTarget target;
	struct TMCDevice device;

	S32 result;

	if ( ! TMC_Find( index, &target ) )
	{
		FPrintf( ErrorOutput(), "No USBTMC instrument at index %lu.\n", index );

		return ( RETURN_FAIL );
	}

	memset( &device, 0, sizeof( device ) );

	result = RETURN_FAIL;

	if ( ( TMC_Open( &device, &target ) ) && ( RunOperation( &device, operation, text, termchar ) ) )
	{
		result = RETURN_OK;
	}

	TMC_Close( &device );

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
	U32 option;
	U32 operation;
	S32 termchar;
	S32 device;
	S32 error;
	S32 result;

	port = NULL;
	request = NULL;
	device = 0;
	operation = ARG_OPERATION_COUNT;
	termchar = TMC_NO_TERMCHAR;
	result = RETURN_FAIL;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "WRITE/K,QUERY/K,READ/S,CLEAR/S,IDENTIFY/S,CAPABILITIES/S,DEVICE/K/N,TERMCHAR/K/N", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2TMC" );

		return ( result );
	}

	for ( option = ARG_WRITE; option < ARG_OPERATION_COUNT; option++ )
	{
		if ( ! options[option] )
		{
			continue;
		}

		if ( operation != ARG_OPERATION_COUNT )
		{
			FPrintf( ErrorOutput(), "Select one USBTMC operation.\n" );

			goto bailout;
		}

		operation = option;
	}

	if ( options[ARG_DEVICE] )
	{
		device = *(LONG *) options[ARG_DEVICE];
	}

	if ( ( device < 0 ) || ( ( options[ARG_DEVICE] ) && ( operation == ARG_OPERATION_COUNT ) ) )
	{
		FPrintf( ErrorOutput(), "Select an operation with an optional nonnegative DEVICE index.\n" );

		goto bailout;
	}

	if ( options[ARG_TERMCHAR] )
	{
		termchar = *(LONG *) options[ARG_TERMCHAR];

		if ( ( ( operation != ARG_QUERY ) && ( operation != ARG_READ ) ) || ( termchar < 0 ) || ( termchar > 255 ) )
		{
			FPrintf( ErrorOutput(), "TERMCHAR needs QUERY or READ and a byte value from 0 to 255.\n" );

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
		if ( operation == ARG_OPERATION_COUNT )
		{
			result = ListInstruments();
		}
		else
		{
			result = RunInstrument( device, operation, (const char *) options[operation], termchar );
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
