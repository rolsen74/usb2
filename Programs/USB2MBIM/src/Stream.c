
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"
#include <interfaces/usb2eth.h>
#include <interfaces/usb2mbim.h>
#include <stdlib.h>

// --

static S32
HexDigit( U8 c )
{
	if ( ( c >= '0' ) && ( c <= '9' ) )
	{
		return ( c - '0' );
	}

	c |= 0x20;

	return ( ( c >= 'a' ) && ( c <= 'f' ) ? 10 + c - 'a' : -1 );
}

// --

static BOOL
ParseUUID( const char *text, U8 *uuid )
{
	U32 index;
	S32 high;
	S32 low;

	if ( strlen( text ) != 36 )
	{
		return ( FALSE );
	}

	for( index = 0; index < 16; index++ )
	{
		if ( ( index == 4 ) || ( index == 6 ) || ( index == 8 ) || ( index == 10 ) )
		{
			if ( *text++ != '-' )
			{
				return ( FALSE );
			}
		}

		high = HexDigit( *text++ );

		low = HexDigit( *text++ );

		if ( ( high < 0 ) || ( low < 0 ) )
		{
			return ( FALSE );
		}

		uuid[index] = ( high << 4 ) | low;
	}

	return ( TRUE );
}

// --

static BOOL
ReadNumber( const char *text, U32 maximum, ULONG *value )
{
	unsigned long number;

	if ( ( ! text[0] ) || ( text[strspn( text, "0123456789" )] ) )
	{
		return ( FALSE );
	}

	number = strtoul( text, NULL, 10 );

	if ( number > maximum )
	{
		return ( FALSE );
	}

	*value = number;

	return ( TRUE );
}

// --

static BOOL
ReadArguments( struct USB2MBIMStreamIO *io, ULONG *unit, int argc, char **argv )
{
	if ( ( argc < 6 ) || ( ! ReadNumber( argv[2], USB2_ETH_MAX_UNITS - 1, unit ) ) ||
		( ! ReadNumber( argv[4], 255, &io->Session ) ) )
	{
		return ( FALSE );
	}

	if ( ! strcmp( argv[3], "ip" ) )
	{
		if ( ! io->Session )
		{
			return ( FALSE );
		}

		io->Kind = USB2_MBIM_IP;
	}
	else if ( ! strcmp( argv[3], "dss" ) )
	{
		io->Kind = USB2_MBIM_DSS;
	}
	else
	{
		return ( FALSE );
	}

	if ( ( argc == 6 ) && ( ! strcmp( argv[5], "close" ) ) )
	{
		io->Operation = USB2_MBIM_STREAM_CLOSE;

		return ( TRUE );
	}

	if ( ( argc == 7 ) && ( ! strcmp( argv[5], "read" ) ) )
	{
		io->Operation = USB2_MBIM_STREAM_READ;

		return ( TRUE );
	}

	if ( ( argc == 7 ) && ( ! strcmp( argv[5], "write" ) ) )
	{
		io->Operation = USB2_MBIM_STREAM_WRITE;

		return ( TRUE );
	}

	if ( ( argc == 7 ) && ( io->Kind == USB2_MBIM_IP ) && ( ! strcmp( argv[5], "config" ) ) )
	{
		io->Operation = USB2_MBIM_STREAM_IP_CONFIG;

		return ( TRUE );
	}

	if ( ( argc < 7 ) || ( argc > 8 ) || ( strcmp( argv[5], "open" ) ) )
	{
		return ( FALSE );
	}

	io->Operation = USB2_MBIM_STREAM_OPEN;

	if ( io->Kind == USB2_MBIM_DSS )
	{
		return ( ( argc == 7 ) && ( ParseUUID( argv[6], io->Service ) ) );
	}

	if ( strlen( argv[6] ) >= sizeof( io->APN ) )
	{
		return ( FALSE );
	}

	memcpy( io->APN, argv[6], strlen( argv[6] ) + 1 );

	if ( ( argc == 7 ) || ( ! strcmp( argv[7], "IPv4" ) ) )
	{
		io->IPType = 1;
	}
	else if ( ! strcmp( argv[7], "IPv6" ) )
	{
		io->IPType = 2;
	}
	else if ( ! strcmp( argv[7], "IPv4v6" ) )
	{
		io->IPType = 3;
	}

	return ( io->IPType != 0 );
}

// --

static S32
RunRequest( struct IOSana2Req *req, struct MsgPort *port, struct USB2MBIMStreamIO *io )
{
	U32 signal;
	U32 mask;

	req->ios2_Req.io_Command = USB2_ETH_CMD_MBIM_STREAM;
	req->ios2_Data = io;
	req->ios2_DataLength = sizeof( *io );

	SendIO( &req->ios2_Req );

	mask = ( 1UL << port->mp_SigBit ) | SIGBREAKF_CTRL_C;

	while( ! CheckIO( &req->ios2_Req ) )
	{
		signal = Wait( mask );

		if ( signal & SIGBREAKF_CTRL_C )
		{
			AbortIO( &req->ios2_Req );

			break;
		}
	}

	return ( WaitIO( &req->ios2_Req ) );
}

// --

S32
MBIM_StreamTool( int argc, char **argv )
{
	struct USB2MBIMStreamIO io;
	struct IOSana2Req *req;
	struct MsgPort *port;

	BPTR file;
	U8 *data;
	LONG length;
	S32 error;
	S32 result;
	ULONG unit;

	memset( &io, 0, sizeof( io ) );

	io.Version = USB2_MBIM_STREAM_VERSION;

	if ( ! ReadArguments( &io, &unit, argc, argv ) )
	{
		FPrintf( ErrorOutput(), "Usage: USB2MBIM stream UNIT ip|dss SESSION open APN|UUID [IPv4|IPv6|IPv4v6]\n"
			"       USB2MBIM stream UNIT ip|dss SESSION close|config FILE|read FILE|write FILE\n" );

		return ( RETURN_FAIL );
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;
	data = NULL;

	req = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *req ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! req )
	{
		goto done;
	}

	if ( OpenDevice( USB2_ETH_DEVICE, unit, &req->ios2_Req, 0 ) )
	{
		FPrintf( ErrorOutput(), "Could not open %s unit %lu.\n", USB2_ETH_DEVICE, unit );

		goto free_request;
	}

	if ( ( io.Operation == USB2_MBIM_STREAM_READ ) || ( io.Operation == USB2_MBIM_STREAM_WRITE ) ||
		( io.Operation == USB2_MBIM_STREAM_IP_CONFIG ) )
	{
		io.Length = io.Operation == USB2_MBIM_STREAM_IP_CONFIG ? MBIM_LOGICAL_BUFFER : 1501;

		data = AllocVecTags( io.Length, TAG_END );

		if ( ! data )
		{
			goto close_device;
		}

		io.Buffer = data;
	}

	if ( io.Operation == USB2_MBIM_STREAM_WRITE )
	{
		file = Open( argv[6], MODE_OLDFILE );

		if ( ! file )
		{
			PrintFault( IoErr(), argv[6] );

			goto close_device;
		}

		length = Read( file, data, io.Length );

		Close( file );

		if ( ( length <= 0 ) || ( (U32) length >= io.Length ) )
		{
			FPrintf( ErrorOutput(), "Packet file must contain 1 to 1500 bytes.\n" );

			goto close_device;
		}

		io.Length = length;
	}

	error = RunRequest( req, port, &io );

	if ( error )
	{
		FPrintf( ErrorOutput(), "MBIM stream %lu on unit %lu failed (I/O error %ld, wire error %lu).\n",
			io.Session, unit, (LONG) error, req->ios2_WireError );

		if ( io.Status != USB2_MBIM_STATUS_UNAVAILABLE )
		{
			FPrintf( ErrorOutput(), "MBIM status %lu.\n", io.Status );
		}

		goto close_device;
	}

	if ( ( io.Operation == USB2_MBIM_STREAM_READ ) || ( io.Operation == USB2_MBIM_STREAM_IP_CONFIG ) )
	{
		file = Open( argv[6], MODE_NEWFILE );

		if ( ! file )
		{
			PrintFault( IoErr(), argv[6] );

			goto close_device;
		}

		length = Write( file, data, io.Actual );

		if ( ( ! Close( file ) ) || ( length < 0 ) || ( (U32) length != io.Actual ) )
		{
			FPrintf( ErrorOutput(), "Could not write %s.\n", argv[6] );

			goto close_device;
		}

		Printf( "%lu bytes, MTU %lu.\n", io.Actual, io.MTU );
	}
	else if ( io.Operation == USB2_MBIM_STREAM_OPEN )
	{
		if ( io.MTU )
		{
			Printf( "MBIM stream %lu open on unit %lu, MTU %lu.\n", io.Session, unit, io.MTU );
		}
		else
		{
			Printf( "MBIM stream %lu open on unit %lu. Fetch the IP configuration before transferring packets.\n",
				io.Session, unit );
		}
	}

	result = RETURN_OK;

close_device:
	FreeVec( data );

	CloseDevice( &req->ios2_Req );

free_request:
	FreeSysObject( ASOT_IOREQUEST, req );

done:
	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --
