
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <devices/usb2ptp.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>

// --

#define PTP_BUFFER_SIZE ( 16U * 1024 * 1024 )

enum Argument
{
	ARG_PATH,
	ARG_CAPTURE,
	ARG_THUMB,
	ARG_DESCRIBE,
	ARG_GET,
	ARG_SET,
	ARG_FILE,
	ARG_FORMAT,
	ARG_COUNT
};

// --

static LONG
ParseCode( const char *text, ULONG *code )
{
	char *end;

	if ( ( *text < '0' ) || ( *text > '9' ) )
	{
		return ( ERROR_BAD_NUMBER );
	}

	errno = 0;
	*code = strtoul( text, &end, 0 );

	return ( ( errno == ERANGE ) || ( end == text ) || ( *end ) || ( *code > 0xffffU ) ? ERROR_BAD_NUMBER : 0 );
}

// --

static LONG
ReadProperty( struct USB2_PTPCameraRequest *request, const char *path )
{
	BPTR file;

	LONG size;
	LONG error;
	UBYTE extra;

	file = Open( path, MODE_OLDFILE );

	if ( ! file )
	{
		return ( IoErr() );
	}

	size = Read( file, request->Data, request->Length );

	if ( size <= 0 )
	{
		error = size < 0 ? IoErr() : ERROR_BAD_NUMBER;
	}
	else if ( ( size == (LONG) request->Length ) && ( Read( file, &extra, 1 ) != 0 ) )
	{
		error = ERROR_OBJECT_TOO_LARGE;
	}
	else
	{
		request->Length = size;
		error = 0;
	}

	Close( file );

	return ( error );
}

// --

static LONG
SaveData( const struct USB2_PTPCameraRequest *request, const char *path )
{
	BPTR file;
	BPTR existing;

	LONG error;

	existing = Lock( path, ACCESS_READ );

	if ( existing )
	{
		UnLock( existing );

		return ( ERROR_OBJECT_EXISTS );
	}

	if ( IoErr() != ERROR_OBJECT_NOT_FOUND )
	{
		return ( IoErr() );
	}

	file = Open( path, MODE_NEWFILE );

	if ( ! file )
	{
		return ( IoErr() );
	}

	error = 0;

	if ( Write( file, request->Data, request->Actual ) != (LONG) request->Actual )
	{
		error = IoErr();

		if ( ! error )
		{
			error = ERROR_DISK_FULL;
		}
	}

	if ( ( ! Close( file ) ) && ( ! error ) )
	{
		error = IoErr();

		if ( ! error )
		{
			error = ERROR_DISK_FULL;
		}
	}

	if ( error )
	{
		Delete( path );
	}

	return ( error );
}

// --

static LONG
SendCameraCommand( struct DevProc *device, struct USB2_PTPCameraRequest *request )
{
	struct MsgPort *reply;
	struct StandardPacket packet;
	struct Message *answer;

	ULONG signals;
	ULONG wait;

	reply = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		return ( ERROR_NO_FREE_STORE );
	}

	memset( &packet, 0, sizeof( packet ) );

	packet.sp_Msg.mn_Node.ln_Name = (STRPTR) &packet.sp_Pkt;
	packet.sp_Msg.mn_ReplyPort = reply;
	packet.sp_Msg.mn_Length = sizeof( packet );
	packet.sp_Pkt.dp_Link = &packet.sp_Msg;
	packet.sp_Pkt.dp_Port = reply;
	packet.sp_Pkt.dp_Action = ACTION_USB2_PTP_CAMERA;
	packet.sp_Pkt.dp_Arg1 = (LONG) (uintptr_t) request;
	packet.sp_Pkt.dp_Arg2 = sizeof( *request );
	wait = ( 1UL << reply->mp_SigBit ) | SIGBREAKF_CTRL_C;

	PutMsg( device->dvp_Port, &packet.sp_Msg );

	while ( ! GetMsg( reply ) )
	{
		signals = Wait( wait );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			__atomic_store_n( &request->Cancelled, TRUE, __ATOMIC_RELAXED );

			Forbid();

			answer = GetMsg( reply );

			if ( ! answer )
			{
				Signal( device->dvp_Port->mp_SigTask, SIGBREAKF_CTRL_D );
			}

			Permit();

			if ( answer )
			{
				break;
			}
		}
	}

	FreeSysObject( ASOT_PORT, reply );

	return ( packet.sp_Pkt.dp_Res1 ? 0 : ( packet.sp_Pkt.dp_Res2 ? packet.sp_Pkt.dp_Res2 : ERROR_ACTION_NOT_KNOWN ) );
}

// --

int
main( void )
{
	struct RDArgs *args;
	struct DevProc *device;
	struct USB2_PTPCameraRequest request;

	LONG values[ARG_COUNT] = { 0 };
	const char *file;
	const char *code;
	LONG error;

	args = ReadArgs( "PATH/A,CAPTURE/S,THUMB/K,DESCRIBE/K,GETPROP/K,SETPROP/K,FILE/K,FORMAT/K", values, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2PTP" );

		return ( RETURN_ERROR );
	}

	request = (struct USB2_PTPCameraRequest){ .Path = (CONST_STRPTR) values[ARG_PATH] };
	error = 0;
	file = (const char *) values[ARG_FILE];
	code = NULL;

	if ( ( !! values[ARG_CAPTURE] + !! values[ARG_THUMB] + !! values[ARG_DESCRIBE] +
		!! values[ARG_GET] + !! values[ARG_SET] ) != 1 )
	{
		error = ERROR_REQUIRED_ARG_MISSING;
		goto done;
	}

	if ( ( ( values[ARG_FORMAT] ) && ( ! values[ARG_CAPTURE] ) ) ||
		( ( values[ARG_FILE] ) && ( ( values[ARG_CAPTURE] ) || ( values[ARG_THUMB] ) ) ) )
	{
		error = ERROR_BAD_NUMBER;
		goto done;
	}

	if ( values[ARG_CAPTURE] )
	{
		request.Operation = USB2_PTP_CAPTURE;
		code = (const char *) values[ARG_FORMAT];
	}
	else if ( values[ARG_THUMB] )
	{
		request.Operation = USB2_PTP_THUMBNAIL;
		file = (const char *) values[ARG_THUMB];
	}
	else if ( values[ARG_DESCRIBE] )
	{
		request.Operation = USB2_PTP_DESCRIBE_PROPERTY;
		code = (const char *) values[ARG_DESCRIBE];
	}
	else if ( values[ARG_GET] )
	{
		request.Operation = USB2_PTP_GET_PROPERTY;
		code = (const char *) values[ARG_GET];
	}
	else
	{
		request.Operation = USB2_PTP_SET_PROPERTY;
		code = (const char *) values[ARG_SET];
	}

	if ( code )
	{
		error = ParseCode( code, &request.Code );

		if ( error )
		{
			goto done;
		}
	}

	if ( request.Operation != USB2_PTP_CAPTURE )
	{
		if ( ! file )
		{
			error = ERROR_REQUIRED_ARG_MISSING;
			goto done;
		}

		request.Length = PTP_BUFFER_SIZE;

		request.Data = AllocVecTags( request.Length, AVT_Type, MEMF_SHARED, TAG_END );

		if ( ! request.Data )
		{
			error = ERROR_NO_FREE_STORE;
			goto done;
		}

		if ( request.Operation == USB2_PTP_SET_PROPERTY )
		{
			error = ReadProperty( &request, file );

			if ( error )
			{
				goto done;
			}
		}
	}

	device = GetDeviceProc( "PTP:", NULL );

	if ( ! device )
	{
		error = IoErr();
		goto done;
	}

	error = SendCameraCommand( device, &request );

	FreeDeviceProc( device );

	if ( ( ! error ) && ( request.Data ) && ( request.Operation != USB2_PTP_SET_PROPERTY ) )
	{
		error = SaveData( &request, file );
	}

done:

	if ( request.Data )
	{
		FreeVec( request.Data );
	}

	FreeArgs( args );

	if ( error )
	{
		PrintFault( error, "USB2PTP" );
	}

	return ( error ? RETURN_ERROR : RETURN_OK );
}

// --
