
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

void
BTUSB_QueueEvent( struct BTUSB *usb, enum BTUSBEventRead kind )
{
	struct USB2_IORequest *request;

	U64 now;
	U64 deadline;
	U32 timeout;

	if ( ( usb->EventPending != BTUSB_EVENT_IDLE ) || ( usb->EventHalted ) )
	{
		return;
	}

	timeout = HCI_USB_TIMEOUT;

	deadline = usb->ReadDeadline;

	if ( ( usb->ResponsePending ) && ( ( ! deadline ) || ( usb->ResponseDeadline < deadline ) ) )
	{
		deadline = usb->ResponseDeadline;
	}

	if ( deadline )
	{
		now = BTUSB_Now( usb );

		if ( now >= deadline )
		{
			return;
		}

		if ( deadline - now < timeout )
		{
			timeout = deadline - now;
		}
	}

	request = usb->Events->IORequests[0];
	request->io_Command = CMD_READ;
	request->io_Data = usb->Events->Buffers[0];
	request->io_Length = usb->Events->BufferSize;
	request->io_Actual = 0;
	request->io_TimeOut = timeout;
	usb->EventPending = kind;

	SendIO( (PTR) request );
}

// --

static S32
BTUSB_EventPacket( struct BTUSB *usb )
{
	struct USB2_IORequest *request;
	enum BTUSBEventRead kind;

	S32 error;
	U32 retry;
	U32 attempts;
	S32 retriedHostError;

	if ( usb->EventHalted )
	{
		if ( usb->EventPollOnly )
		{
			return ( USB2Err_Host_Stall );
		}

		if ( ! usb->USB2->USB2_EPRes_Destall( usb->Events ) )
		{
			return ( USB2Err_Host_Stall );
		}

		usb->EventHalted = FALSE;
	}

	request = usb->Events->IORequests[0];
	attempts = usb->CheckingReadiness ? 4 : 3;
	retriedHostError = FALSE;

	for( retry = 0; retry < attempts; retry++ )
	{
		BTUSB_QueueEvent( usb, usb->EventPollOnly ? BTUSB_EVENT_PREFETCH : BTUSB_EVENT_ON_DEMAND );

		kind = usb->EventPending;

		if ( kind == BTUSB_EVENT_IDLE )
		{
			return ( BT_HCI_TRANSPORT_TIMEOUT );
		}

		if ( ( usb->EventPollOnly ) && ( ! CheckIO( (PTR) request ) ) )
		{
			return ( BT_HCI_TRANSPORT_TIMEOUT );
		}

		error = BTUSB_Wait( usb, request );
		usb->EventPending = BTUSB_EVENT_IDLE;

		// Retry a failed split interrupt poll before any HCI event bytes arrive.
		// Keep waiting for the original command's reply.
		if ( ( retry + 1 < attempts ) && ( ! retriedHostError ) &&
			( error == USB2Err_Host_HostError ) && ( ! request->io_Actual ) && ( ! usb->FrameUsed ) )
		{
			retriedHostError = TRUE;

			continue;
		}

		// Allow more time for the initial Reset completion.
		if ( ( usb->CheckingReadiness ) && ( retry + 1 < attempts ) &&
			( ! request->io_Actual ) &&
			( ( ! error ) || ( error == USB2Err_Host_Timeout ) ||
			  ( ( error == USB2Err_Host_HostError ) && ( ! usb->FrameUsed ) ) ) )
		{
			continue;
		}

		if ( ( ( ! error ) || ( error == USB2Err_Host_Timeout ) ) && ( ! request->io_Actual ) )
		{
			if ( kind == BTUSB_EVENT_PREFETCH )
			{
				continue;
			}

			return ( BT_HCI_TRANSPORT_TIMEOUT );
		}

		if ( error )
		{
			// Cancellation can win after USB has already delivered the packet.
			if ( ( error == IOERR_ABORTED ) && ( ! request->io_Error ) &&
				( request->io_Actual <= usb->Events->BufferSize ) )
			{
				usb->EventOffset = 0;
				usb->EventBytes = request->io_Actual;
			}

			if ( ( error == USB2Err_Host_Stall ) || ( request->io_Error == USB2Err_Host_Stall ) )
			{
				usb->EventHalted = TRUE;
			}

			return ( error );
		}

		if ( request->io_Actual > usb->Events->BufferSize )
		{
			return ( USB2Err_Host_Overflow );
		}

		usb->EventOffset = 0;
		usb->EventBytes = request->io_Actual;

		return ( 0 );
	}

	return ( BT_HCI_TRANSPORT_TIMEOUT );
}

// --

static void
AccountACLEvent( struct BTUSB *usb )
{
	const U8 *frame;

	U32 offset;
	U16 handle;

	frame = usb->EventFrame;
	handle = usb->ACLTrace.Handle;

	if ( handle == 0xffff )
	{
		return;
	}

	if ( ( frame[0] == 0x13 ) && ( usb->FrameLength >= 3 ) && ( usb->FrameLength == 3U + 4U * frame[2] ) )
	{
		for( offset = 3; offset < usb->FrameLength; offset += 4 )
		{
			if ( ( frame[offset] | ( (U16) frame[offset + 1] << 8 ) ) == handle )
			{
				usb->ACLTrace.Completed += frame[offset + 2] | ( (U16) frame[offset + 3] << 8 );
			}
		}
	}
	else if ( ( frame[0] == 0x05 ) && ( usb->FrameLength == 6 ) && ( ! frame[2] ) &&
		( ( frame[3] | ( (U16) frame[4] << 8 ) ) == handle ) )
	{
		usb->ACLTrace.DisconnectReason = frame[5];
	}
}

// --

S32
BTUSB_ReadWireEvent( struct BTUSB *usb, const U8 **data, U32 *length )
{
	U32 reads;
	U16 opcode;
	S32 error;
	const U8 *packet;

	reads = sizeof( usb->EventFrame );
	error = 0;

	while( usb->FrameUsed < usb->FrameLength )
	{
		error = BTUSB_StopError( usb );

		if ( error )
		{
			break;
		}

		if ( usb->EventOffset == usb->EventBytes )
		{
			if ( ! reads-- )
			{
				error = USB2Err_Host_RuntPacket;

				break;
			}

			error = BTUSB_EventPacket( usb );

			if ( error )
			{
				break;
			}

			continue;
		}

		packet = usb->Events->Buffers[0];
		usb->EventFrame[usb->FrameUsed++] = packet[usb->EventOffset++];

		if ( usb->FrameUsed == 2 )
		{
			usb->FrameLength = 2U + usb->EventFrame[1];
		}
	}

	if ( error )
	{
		if ( usb->ResponsePending )
		{
			usb->UncertainOpcode = usb->CommandOpcode;
			usb->UncertainResponse = TRUE;
			usb->ResponsePending = FALSE;
		}

		if ( ( error == USB2Err_Host_Stall ) || ( error == USB2Err_Host_RuntPacket ) )
		{
			usb->FrameUsed = 0;
			usb->FrameLength = 2;
		}

		return ( error );
	}

	AccountACLEvent( usb );

	*data = usb->EventFrame;
	*length = usb->FrameLength;
	opcode = 0;

	if ( ( usb->EventFrame[0] == 0x0e ) && ( usb->FrameLength >= 5 ) )
	{
		usb->CommandCredits = usb->EventFrame[2];
		usb->CommandCreditUnknown = FALSE;
		if ( usb->FrameLength >= 6 )
		{
			opcode = usb->EventFrame[3] | ( (U16) usb->EventFrame[4] << 8 );
		}
	}
	else if ( ( usb->EventFrame[0] == 0x0f ) && ( usb->FrameLength == 6 ) )
	{
		usb->CommandCredits = usb->EventFrame[3];
		usb->CommandCreditUnknown = FALSE;
		opcode = usb->EventFrame[4] | ( (U16) usb->EventFrame[5] << 8 );
	}

	if ( ( opcode == HCI_RESET_OPCODE ) && ( usb->EventFrame[0] == 0x0e ) &&
		( usb->FrameLength == 6 ) && ( ! usb->EventFrame[5] ) &&
		( ( ( usb->ResponsePending ) && ( opcode == usb->CommandOpcode ) ) ||
		  ( ( usb->UncertainResponse ) && ( opcode == usb->UncertainOpcode ) ) ) )
	{
		usb->UncertainResponse = FALSE;
		usb->DeferredCount = 0;
	}

	if ( ( usb->ResponsePending ) && ( opcode ) && ( opcode == usb->CommandOpcode ) )
	{
		usb->ResponsePending = FALSE;
	}

	if ( ( usb->UncertainResponse ) && ( opcode ) && ( opcode == usb->UncertainOpcode ) )
	{
		usb->UncertainResponse = FALSE;
	}

	usb->FrameUsed = 0;
	usb->FrameLength = 2;

	return ( 0 );
}

// --

S32
BTUSB_ReadEventChunk( PTR context, const U8 **data, U32 *length )
{
	struct BTUSB *usb;

	U8 index;

	usb = context;

	if ( ( usb->ResponsePending ) || ( ! usb->DeferredCount ) )
	{
		return ( BTUSB_ReadWireEvent( usb, data, length ) );
	}

	index = usb->DeferredHead;
	*data = usb->DeferredEvents[index];
	*length = usb->DeferredLength[index];
	usb->DeferredHead = ( index + 1 ) % BTUSB_DEFERRED_EVENTS;
	usb->DeferredCount--;

	return ( 0 );
}

// --

S32
BTUSB_PollEvent( PTR context, const U8 **data, U32 *length )
{
	struct BTUSB *usb;

	S32 error;

	usb = context;
	*length = 0;

	if ( usb->ResponsePending )
	{
		return ( 0 );
	}

	usb->EventPollOnly = TRUE;

	error = BTUSB_ReadEventChunk( usb, data, length );

	usb->EventPollOnly = FALSE;

	return ( error == BT_HCI_TRANSPORT_TIMEOUT ? 0 : error );
}

// --

void
BTUSB_CancelEvent( struct BTUSB *usb )
{
	struct USB2_IORequest *request;

	usb->EventBytes = 0;
	usb->EventOffset = 0;
	usb->FrameUsed = 0;
	usb->FrameLength = 2;

	if ( usb->ResponsePending )
	{
		usb->UncertainOpcode = usb->CommandOpcode;
		usb->UncertainResponse = TRUE;
		usb->ResponsePending = FALSE;
	}

	if ( ! usb->EventPending )
	{
		return;
	}

	request = usb->Events->IORequests[0];

	if ( ! CheckIO( (PTR) request ) )
	{
		AbortIO( (PTR) request );
	}

	WaitIO( (PTR) request );

	usb->EventPending = BTUSB_EVENT_IDLE;
}

// --
