
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include <proto/dos.h>
#include "../Common/AudioDevice.h"
#include "EndpointList.h"

// --

S32
Audio_TestQueryEndpoints( struct IOStdReq *io, struct AudioEndpoint *entries, U32 capacity, U32 *count, BOOL *usbComplete )
{
	S32 error;

	*count = 0;
	io->io_Command = AUDIO_CMD_ENUM_ENDPOINTS;
	io->io_Data = entries;
	io->io_Length = capacity * sizeof( *entries );
	io->io_Offset = AUDIO_ENDPOINT_NATIVE_VERSION;

	if ( usbComplete )
	{
		io->io_Offset |= AUDIO_ENDPOINT_ENUM_TRY_USB;
	}

	error = DoIO( (PTR) io );

	if ( ( usbComplete ) && ( error == IOERR_NOCMD ) )
	{
		io->io_Offset = AUDIO_ENDPOINT_NATIVE_VERSION;

		error = DoIO( (PTR) io );
	}

	if ( error == IOERR_NOCMD )
	{
		io->io_Offset = AUDIO_ENDPOINT_VERSION;

		error = DoIO( (PTR) io );
	}

	if ( error )
	{
		return ( error );
	}

	if ( ( io->io_Actual > io->io_Length ) || ( io->io_Actual % sizeof( *entries ) ) )
	{
		return ( IOERR_BADLENGTH );
	}

	*count = io->io_Actual / sizeof( *entries );

	if ( usbComplete )
	{
		*usbComplete = ! ( io->io_Offset & AUDIO_ENDPOINT_ENUM_USB_BUSY );
	}

	return ( 0 );
}

// --

struct AudioEndpoint *
Audio_TestGetEndpoints( U32 *count, BOOL *usbComplete )
{
	struct AudioEndpoint *entries;
	struct MsgPort *port;
	struct IOStdReq io;

	S32 error;

	*count = 0;

	entries = AllocVecTags( AUDIO_ENDPOINT_CAPACITY * sizeof( *entries ), AVT_Type, MEMF_SHARED, TAG_END );

	if ( ! entries )
	{
		return ( NULL );
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		FreeVec( entries );

		return ( NULL );
	}

	io = (struct IOStdReq) { 0 };
	io.io_Message.mn_Length = sizeof( io );
	io.io_Message.mn_ReplyPort = port;

	error = OpenDevice( AUDIO_DEVICE_NAME, USB2_MEDIA_QUERY_UNIT, (PTR) & io, 0 );

	if ( ! error )
	{
		error = Audio_TestQueryEndpoints( & io, entries, AUDIO_ENDPOINT_CAPACITY, count, usbComplete );

		CloseDevice( (PTR) & io );
	}

	FreeSysObject( ASOT_PORT, port );

	if ( error )
	{
		Printf( "Audio endpoint query failed: %ld\n", error );

		FreeVec( entries );

		entries = NULL;
	}

	return ( entries );
}
