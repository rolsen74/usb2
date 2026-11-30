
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

static const char Version[] __attribute__((used)) = "$VER: USB2TMC 1.2 (30.11.2026)";

enum
{
	ARG_WRITE,
	ARG_QUERY,
	ARG_READ,
	ARG_CLEAR,
	ARG_IDENTIFY,
	ARG_CAPABILITIES,
	ARG_STATUS,
	ARG_WAITSRQ,
	ARG_TRIGGER,
	ARG_REN,
	ARG_LOCAL,
	ARG_LOCKOUT,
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
RunUSB488( struct TMCDevice *device, U32 operation, U16 remoteEnable )
{
	U8 statusByte;
	BOOL success;

	if ( device->Protocol != TMC_USB488_PROTOCOL )
	{
		FPrintf( ErrorOutput(), "This operation requires a USB488 instrument.\n" );

		return ( FALSE );
	}

	switch ( operation )
	{
		case ARG_TRIGGER:
			return ( TMC488_Trigger( device ) );

		case ARG_REN:
			return ( TMC488_Panel( device, TMC488_REN_CONTROL, remoteEnable ) );

		case ARG_LOCAL:
			return ( TMC488_Panel( device, TMC488_GO_TO_LOCAL, 0 ) );

		case ARG_LOCKOUT:
			return ( TMC488_Panel( device, TMC488_LOCAL_LOCKOUT, 0 ) );

		case ARG_STATUS:
		case ARG_WAITSRQ:
			success = ( operation == ARG_STATUS ) ? TMC488_ReadStatus( device, &statusByte ) :
				TMC488_WaitSRQ( device, &statusByte );

			if ( success )
			{
				Printf( "$%02lx\n", (U32) statusByte );
			}

			return ( success );
	}

	return ( FALSE );
}

// --

static BOOL
RunOperation( struct TMCDevice *device, U32 operation, const char *command, S32 termchar, U16 remoteEnable )
{
	switch ( operation )
	{
		case ARG_STATUS:
		case ARG_WAITSRQ:
		case ARG_TRIGGER:
		case ARG_REN:
		case ARG_LOCAL:
		case ARG_LOCKOUT:
			return ( RunUSB488( device, operation, remoteEnable ) );

		case ARG_CLEAR:
			return ( TMC_Clear( device ) );

		case ARG_IDENTIFY:
			return ( TMC_Identify( device ) );

		case ARG_CAPABILITIES:
			Printf( "USBTMC interface capabilities $%02lx, device capabilities $%02lx\n",
				(U32) device->InterfaceCaps, (U32) device->DeviceCaps );

			if ( device->Protocol == TMC_USB488_PROTOCOL )
			{
				Printf( "USB488 BCD version $%04lx, interface capabilities $%02lx, device capabilities $%02lx\n",
					(U32) device->USB488Version, (U32) device->USB488InterfaceCaps, (U32) device->USB488DeviceCaps );
			}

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

	if ( ( operation != ARG_READ ) && ( ! SendCommand( device, command ) ) )
	{
		return ( FALSE );
	}

	return ( operation == ARG_WRITE || TMC_Read( device, Output(), termchar ) );
}

// --

static S32
RunInstrument( U32 index, U32 operation, const char *command, S32 termchar, U16 remoteEnable )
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

	if ( ( TMC_Open( &device, &target ) ) && ( RunOperation( &device, operation, command, termchar, remoteEnable ) ) )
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
	const char *command;
	S32 remoteEnable;
	U32 option;
	U32 operation;
	S32 termchar;
	S32 device;
	S32 error;
	S32 result;

	port = NULL;
	request = NULL;
	device = 0;
	command = NULL;
	remoteEnable = 0;
	operation = ARG_OPERATION_COUNT;
	termchar = TMC_NO_TERMCHAR;
	result = RETURN_FAIL;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "WRITE/K,QUERY/K,READ/S,CLEAR/S,IDENTIFY/S,CAPABILITIES/S,STATUS/S,WAITSRQ/S,TRIGGER/S,REN/K/N,LOCAL/S,LOCKOUT/S,DEVICE/K/N,TERMCHAR/K/N", options, NULL );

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

	if ( operation == ARG_REN )
	{
		remoteEnable = *(const LONG *) options[ARG_REN];

		if ( ( remoteEnable != 0 ) && ( remoteEnable != 1 ) )
		{
			FPrintf( ErrorOutput(), "REN needs 0 (de-assert) or 1 (assert).\n" );

			goto bailout;
		}
	}

	if ( ( operation == ARG_WRITE ) || ( operation == ARG_QUERY ) )
	{
		command = (const char *) options[operation];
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
			result = RunInstrument( device, operation, command, termchar, remoteEnable );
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
