
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static void
DeferEvent( struct BTUSB *usb, const U8 *event, U32 length )
{
	U32 index;

	// Opcode zero updates command credits without completing a command.
	if ( ( ( event[0] == 0x0e ) && ( length >= 5 ) && ( ! event[3] ) && ( ! event[4] ) ) ||
		( ( event[0] == 0x0f ) && ( length == 6 ) && ( ! event[4] ) && ( ! event[5] ) ) )
	{
		return;
	}

	index = ( usb->DeferredHead + usb->DeferredCount ) % BTUSB_DEFERRED_EVENTS;

	CopyMem( event, usb->DeferredEvents[index], length );

	usb->DeferredLength[index] = length;
	usb->DeferredCount++;
}

// --

static S32
WaitForCommandState( struct BTUSB *usb, S32 retire )
{
	const U8 *event;

	U32 length;
	S32 error;

	usb->ReadDeadline = BTUSB_Now( usb ) + HCI_USB_TIMEOUT;
	error = 0;

	while ( retire ? usb->UncertainResponse : ! usb->CommandCredits )
	{
		if ( usb->DeferredCount == BTUSB_DEFERRED_EVENTS )
		{
			error = USB2Err_Host_Overflow;

			break;
		}

		if ( BTUSB_Now( usb ) >= usb->ReadDeadline )
		{
			error = BT_HCI_TRANSPORT_TIMEOUT;

			break;
		}

		error = BTUSB_ReadWireEvent( usb, &event, &length );

		if ( error )
		{
			break;
		}

		if ( ( ! retire ) || ( usb->UncertainResponse ) )
		{
			DeferEvent( usb, event, length );
		}
	}

	usb->ReadDeadline = 0;

	return ( error );
}

// --

static S32
CanRetryReset( const struct BTUSB *usb, U16 opcode, S32 error )
{
	// Preserve the one-shot adapter readiness workaround only when no explicit zero was received.
	return ( ( error == BT_HCI_TRANSPORT_TIMEOUT ) && ( opcode == HCI_RESET_OPCODE ) &&
		( usb->CheckingReadiness ) && ( ! usb->ResetRetried ) && ( ( usb->CommandCredits ) || ( usb->CommandCreditUnknown ) ) );
}

// --

S32
BTUSB_StartCommand( PTR context, const U8 *command, U32 length )
{
	struct BTUSB *usb;
	struct USB2_EPResource *control;
	struct USB2_IORequest *request;
	struct USB2_SetupData *setup;

	S32 error;
	S32 retryReset;
	U16 opcode;

	usb = context;

	if ( ( ! command ) || ( length < 3 ) || ( length != 3U + command[2] ) )
	{
		return ( USB2Err_Stack_InvalidStructure );
	}

	opcode = command[0] | ( (U16) command[1] << 8 );

	if ( ! opcode )
	{
		return ( USB2Err_Stack_InvalidStructure );
	}

	retryReset = FALSE;

	if ( usb->ResponsePending )
	{
		usb->UncertainResponse = TRUE;
		usb->UncertainOpcode = usb->CommandOpcode;
		usb->ResponsePending = FALSE;
	}

	if ( usb->UncertainResponse )
	{
		error = WaitForCommandState( usb, TRUE );

		if ( ( usb->UncertainOpcode == HCI_RESET_OPCODE ) && ( CanRetryReset( usb, opcode, error ) ) )
		{
			// Reset can be repeated after a bounded drain of the event endpoint.
			BTUSB_CancelEvent( usb );

			retryReset = TRUE;
		}
		else if ( error )
		{
			return ( error );
		}
	}

	if ( ( ! usb->CommandCredits ) && ( ! retryReset ) )
	{
		error = WaitForCommandState( usb, FALSE );

		if ( error )
		{
			return ( error );
		}
	}

	control = usb->Registration->Res_Control;
	request = control->IORequests[0];
	setup = control->SetupData;

	setup->RequestType = REQTYPE_Write | REQTYPE_Class |
		usb->CommandRecipient;
	setup->RequestCode = 0;
	setup->Value = 0;
	setup->Index = ( usb->CommandRecipient == REQTYPE_Interface ) ? LE_SWAP16( usb->InterfaceNumber ) : 0;
	setup->Length = LE_SWAP16( length );
	request->io_Command = CMD_WRITE;
	request->io_SetupData = setup;
	request->io_SetupLength = sizeof( *setup );
	request->io_Data = (PTR) command;
	request->io_Length = length;
	request->io_TimeOut = HCI_USB_TIMEOUT;
	request->io_Actual = 0;

	error = BTUSB_StopError( usb );

	if ( error )
	{
		request->io_Data = NULL;

		return ( error );
	}

	SendIO( (PTR) request );

	if ( usb->CommandCredits )
	{
		usb->CommandCredits--;
	}

	usb->CommandCreditUnknown = usb->CommandCredits == 0;

	if ( retryReset )
	{
		usb->ResetRetried = TRUE;
		usb->UncertainResponse = FALSE;
	}

	error = BTUSB_Wait( usb, request );

	request->io_Data = NULL;

	if ( ( ! error ) && ( request->io_Actual != length ) )
	{
		error = USB2Err_Host_RuntPacket;
	}

	if ( error )
	{
		// Failed host requests may report zero bytes after the controller accepted the command.
		usb->UncertainResponse = TRUE;
		usb->UncertainOpcode = opcode;

		return ( error );
	}

	usb->CommandOpcode = opcode;
	usb->ResponsePending = TRUE;

	usb->ResponseDeadline = BTUSB_Now( usb ) +
		( usb->CheckingReadiness ? HCI_READY_TIMEOUT : HCI_USB_TIMEOUT );

	return ( 0 );
}

// --
