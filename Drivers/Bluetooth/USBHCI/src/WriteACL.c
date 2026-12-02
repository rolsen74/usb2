
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
BTUSB_WriteACL( PTR context, const U8 *data, U32 length )
{
	struct BTUSB *usb;
	struct USB2_IORequest *request;

	U8 *buffer;
	U32 byte;
	S32 error;

	usb = context;

	if ( length > usb->ACLOut->BufferSize )
	{
		return ( USB2Err_Host_Overflow );
	}

	request = usb->ACLOut->IORequests[0];
	buffer = usb->ACLOut->Buffers[0];

	for( byte = 0; byte < length; byte++ )
	{
		buffer[byte] = data[byte];
	}

	request->io_Command = CMD_WRITE;
	request->io_Data = buffer;
	request->io_Length = length;
	request->io_Actual = 0;

	if ( usb->PrefetchEvents )
	{
		BTUSB_QueueEvent( usb, BTUSB_EVENT_PREFETCH );
	}

	if ( length >= 4 )
	{
		usb->ACLTrace.Handle = ( data[0] | ( (U16) data[1] << 8 ) ) & 0x0fff;
	}

	error = BTUSB_Do( usb, request );

	if ( ( ( ! error ) || ( error == IOERR_ABORTED && ! request->io_Error ) ) && ( request->io_Actual == length ) )
	{
		usb->ACLTrace.Sent++;
	}

	// A cancel can reach the waiter after the controller accepted the entire ACL fragment.
	if ( ( error == IOERR_ABORTED ) && ( ! request->io_Error ) && ( request->io_Actual == length ) )
	{
		return ( 0 );
	}

	BTUSB_RecoverStall( usb, usb->ACLOut, error );

	if ( ( ! error ) && ( request->io_Actual != length ) )
	{
		return ( USB2Err_Host_RuntPacket );
	}

	return ( error );
}

// --
