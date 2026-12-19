
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <exec/errors.h>
#include <proto/exec.h>
#include <devices/usb2.h>
#include <devices/timer.h>
#include <interfaces/usb2media.h>
#include "../inc/VideoDevice.h"
#include "Preview.h"

// --

static void
ReleaseIsoBuffers( struct VideoTestBuffers *buffers )
{
	U32 index;

	if ( buffers->Allocator )
	{
		for ( index = 0; index < VIDEO_ISO_BUFFERS; index++ )
		{
			buffers->Allocator->USB2_IO_FreeBuffer( buffers->Iso.Buffer[index] );

			buffers->Iso.Buffer[index] = NULL;
		}

		DropInterface( (PTR) buffers->Allocator );

		buffers->Allocator = NULL;
	}
}

// --

S32
VideoTest_PrepareIsoBuffers( struct IOStdReq *ioreq, struct VideoTestBuffers *buffers, S32 trace )
{
	U32 index;
	S32 error;

	if ( buffers->Allocator )
	{
		return ( IOERR_UNITBUSY );
	}

	ioreq->io_Command = VIDEO_CMD_GET_ISO_BUFFER_SIZE;
	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;

	error = DoIO( (PTR) ioreq );

	if ( ( error == IOERR_NOCMD ) || ( ( ! error ) && ( ! ioreq->io_Actual ) ) )
	{
		if ( trace )
		{
			DebugPrintF( "USB2Video: using driver capture buffers for this mode\n" );
		}

		return ( 0 );
	}

	if ( error )
	{
		return ( error );
	}

	buffers->Iso.Size = ioreq->io_Actual;

	buffers->Allocator = (PTR) GetInterface( (PTR) ioreq->io_Device, USB2_MEDIA_INTERFACE, USB2_MEDIA_INTERFACE_VERSION, NULL );

	if ( ( buffers->Allocator ) && ( buffers->Allocator->Data.PositiveSize < sizeof( *buffers->Allocator ) ) )
	{
		DropInterface( (PTR) buffers->Allocator );

		buffers->Allocator = NULL;
	}

	if ( ! buffers->Allocator )
	{
		if ( trace )
		{
			DebugPrintF( "USB2Video: no media allocator, using driver capture buffers\n" );
		}

		return ( 0 );
	}

	for ( index = 0; index < VIDEO_ISO_BUFFERS; index++ )
	{
		buffers->Iso.Buffer[index] = buffers->Allocator->USB2_IO_AllocBuffer( buffers->Iso.Size );

		if ( ! buffers->Iso.Buffer[index] )
		{
			ReleaseIsoBuffers( buffers );

			if ( trace )
			{
				DebugPrintF( "USB2Video: DMA allocation failed, using driver capture buffers\n" );
			}

			return ( 0 );
		}
	}

	ioreq->io_Command = VIDEO_CMD_SET_ISO_BUFFERS;
	ioreq->io_Data = & buffers->Iso;
	ioreq->io_Length = sizeof( buffers->Iso );

	error = DoIO( (PTR) ioreq );

	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;

	if ( error )
	{
		ReleaseIsoBuffers( buffers );
	}
	else if ( trace )
	{
		DebugPrintF( "USB2Video: using caller-owned DMA capture buffers\n" );
	}

	return ( error );
}

// --

S32
VideoTest_StopCapture( struct IOStdReq *ioreq, struct VideoTestBuffers *buffers )
{
	S32 error;

	ioreq->io_Command = VIDEO_CMD_STOP;
	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;
	ioreq->io_Offset = 0;

	error = DoIO( (PTR) ioreq );

	if ( ( error == IOERR_ABORTED ) && ( buffers->Allocator ) )
	{
		error = DoIO( (PTR) ioreq );
	}

	// On the still-open stream, STOP reports OPENFAIL only after draining.
	if ( ( ! error ) || ( error == USB2Err_Device_Detached ) ||
		( ( error == IOERR_OPENFAIL ) && ( ioreq->io_Unit ) ) )
	{
		ReleaseIsoBuffers( buffers );
	}

	return ( error );
}

// --
