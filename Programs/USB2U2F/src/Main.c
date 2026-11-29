
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "U2F.h"

#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>

// --

struct USB2IFace *IUSB2;
struct TimerIFace *IU2FTimer;

static const char Version[] __attribute__((used)) = "$VER: USB2U2F 1.0 (29.11.2026)";

enum
{
	ARG_DEVICE,
	ARG_VERSION,
	ARG_PING,
	ARG_APDU,
	ARG_COUNT
};

// --

static S32
HexDigit( char digit )
{
	if ( ( digit >= '0' ) && ( digit <= '9' ) )
	{
		return ( digit - '0' );
	}

	if ( ( digit >= 'a' ) && ( digit <= 'f' ) )
	{
		return ( digit - 'a' + 10 );
	}

	if ( ( digit >= 'A' ) && ( digit <= 'F' ) )
	{
		return ( digit - 'A' + 10 );
	}

	return ( -1 );
}

// --

static U32
ParseAPDU( const char *text, U8 *data )
{
	U32 length;
	U32 index;
	S32 high;
	S32 low;

	length = strlen( text );

	if ( ( length < 8 ) || ( length & 1 ) || ( length > 2 * U2F_PAYLOAD_MAX ) )
	{
		return ( 0 );
	}

	for( index = 0; index < length; index += 2 )
	{
		high = HexDigit( text[index] );

		low = HexDigit( text[index + 1] );

		if ( ( high < 0 ) || ( low < 0 ) )
		{
			return ( 0 );
		}

		data[index / 2] = ( high << 4 ) | low;
	}

	return ( length / 2 );
}

// --

static BOOL
RunU2FCommand( struct U2FDevice *device, const LONG *options, U8 *data )
{
	static const U8 version[] = { 0, 3, 0, 0, 0, 0, 0 };
	U32 index;
	U32 length;
	U32 reply;
	U8 command;

	if ( ! U2F_Initialize( device, data ) )
	{
		FPrintf( ErrorOutput(), "Could not open a FIDO HID channel.\n" );

		return ( FALSE );
	}

	command = U2F_MSG;

	if ( options[ARG_VERSION] )
	{
		length = sizeof( version );

		memcpy( data, version, length );
	}
	else if ( options[ARG_PING] )
	{
		command = U2F_PING;
		length = *(LONG *) options[ARG_PING];

		for( index = 0; index < length; index++ )
		{
			data[index] = index;
		}
	}
	else
	{
		length = ParseAPDU( (const char *) options[ARG_APDU], data );

		if ( ! length )
		{
			FPrintf( ErrorOutput(), "APDU requires an even-length hex string containing at least the four APDU header bytes.\n" );

			return ( FALSE );
		}
	}

	if ( ! U2F_Exchange( device, command, data, length, & reply ) )
	{
		FPrintf( ErrorOutput(), "FIDO HID exchange failed.\n" );

		return ( FALSE );
	}

	if ( command == U2F_PING )
	{
		for( index = 0; ( index < reply ) && ( data[index] == (U8) index ); index++ )
		{
		}

		if ( ( reply != length ) || ( index != reply ) )
		{
			FPrintf( ErrorOutput(), "Unexpected FIDO HID ping response.\n" );

			return ( FALSE );
		}

		Printf( "FIDO HID echoed %lu bytes.\n", reply );

		return ( TRUE );
	}

	if ( reply < 2 )
	{
		FPrintf( ErrorOutput(), "U2F response is missing the status word.\n" );

		return ( FALSE );
	}

	if ( options[ARG_VERSION] )
	{
		if ( ( reply != 8 ) || ( memcmp( data, "U2F_V2", 6 ) ) || ( data[6] != 0x90 ) || ( data[7] != 0 ) )
		{
			FPrintf( ErrorOutput(), "Unexpected U2F version response (status %02lx%02lx).\n",
				(U32) data[reply - 2], (U32) data[reply - 1] );

			return ( FALSE );
		}

		Printf( "U2F_V2\n" );
	}
	else
	{
		for( index = 0; index < reply; index++ )
		{
			Printf( "%02lx", (U32) data[index] );
		}

		Printf( "\n" );
	}

	return ( TRUE );
}

// --

static S32
Scan( const LONG *options, U32 wanted, BOOL run )
{
	struct USB2_Interface ifc;
	struct USB2_Device_Desc descriptor;
	struct U2FDevice device;

	static U8 data[U2F_PAYLOAD_MAX];
	U32 candidate;
	U32 index;
	BOOL ok;

	index = 0;

	for( candidate = 0; ; candidate++ )
	{
		if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_HID, USB2Tag_Find_SeeClaimed, TRUE,
			USB2Tag_Find_Index, candidate, USB2Tag_Find_Copy, & ifc, TAG_END ) != & ifc )
		{
			break;
		}

		if ( ! U2F_Open( & device, & ifc ) )
		{
			continue;
		}

		if ( ( run ) && ( index == wanted ) )
		{
			ok = RunU2FCommand( & device, options, data );

			U2F_Close( & device );

			return ( ok ? RETURN_OK : RETURN_FAIL );
		}

		if ( ! run )
		{
			if ( USB2_Attr_Get( ifc.FKT_ID, USB2Tag_Attr_DeviceDesc, & descriptor, sizeof( descriptor ) ) == sizeof( descriptor ) )
			{
				Printf( "%lu  %04lx:%04lx  interface %lu\n", index,
					(U32) LE_SWAP16( descriptor.VendorID ), (U32) LE_SWAP16( descriptor.DeviceID ), ifc.IFC_Num );
			}
			else
			{
				Printf( "%lu  interface %lu\n", index, ifc.IFC_Num );
			}
		}

		U2F_Close( & device );

		index++;
	}

	if ( run )
	{
		FPrintf( ErrorOutput(), "No available FIDO HID interface at index %lu.\n", wanted );

		return ( RETURN_FAIL );
	}

	if ( ! index )
	{
		Printf( "No available FIDO HID interfaces found.\n" );
	}

	return ( RETURN_OK );
}

// --

static S32
ScanWithTimer( const LONG *options, U32 wanted, struct MsgPort *port )
{
	struct TimeRequest *timer;

	S32 result;
	S32 error;

	result = RETURN_FAIL;

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! timer )
	{
		return ( result );
	}

	error = OpenDevice( TIMERNAME, UNIT_MICROHZ, & timer->Request, 0 );

	if ( ! error )
	{
		IU2FTimer = (PTR) GetInterface( (PTR) timer->Request.io_Device, "main", 1, NULL );

		if ( IU2FTimer )
		{
			result = Scan( options, wanted, TRUE );

			DropInterface( (PTR) IU2FTimer );
		}
		else
		{
			FPrintf( ErrorOutput(), "Could not open the timer.device main interface.\n" );
		}

		CloseDevice( & timer->Request );
	}
	else
	{
		FPrintf( ErrorOutput(), "Could not open timer.device (%ld).\n", error );
	}

	FreeSysObject( ASOT_IOREQUEST, timer );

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
	S32 result;
	S32 error;
	S32 wanted;
	S32 ping;
	U32 commands;

	port = NULL;
	request = NULL;
	result = RETURN_FAIL;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "DEVICE/K/N,VERSION/S,PING/K/N,APDU/K", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2U2F" );

		return ( result );
	}

	wanted = options[ARG_DEVICE] ? *(LONG *) options[ARG_DEVICE] : 0;
	ping = options[ARG_PING] ? *(LONG *) options[ARG_PING] : 0;
	commands = ( options[ARG_VERSION] != 0 ) + ( options[ARG_PING] != 0 ) + ( options[ARG_APDU] != 0 );

	if ( ( commands > 1 ) || ( wanted < 0 ) || ( ping < 0 ) || ( ping > (S32) U2F_PAYLOAD_MAX ) ||
		( ( options[ARG_DEVICE] ) && ( ! commands ) ) )
	{
		FPrintf( ErrorOutput(), "Use VERSION, PING (0 to %lu bytes), or APDU, with an optional DEVICE index.\n", U2F_PAYLOAD_MAX );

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
		result = commands ? ScanWithTimer( options, wanted, port ) : Scan( options, wanted, FALSE );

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
