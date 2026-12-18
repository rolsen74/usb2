
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HUB.h"

// --

static SEC_CODE U32
ReadPort( struct USBBase *usbbase, struct intern *in, U32 port, struct USB2_PortStatus *status )
{
	U64 deadline;
	S32 error;

	deadline = in->ControlDeadline;

	do
	{
		in->ControlDeadline = MIN( deadline, HUB_Uptime( usbbase ) + 100000 );

		error = HUB__Port_Status_Get( usbbase, in, port, status );

		in->ControlDeadline = deadline;

		if ( ( ! error ) || ( error == USB2Err_Device_Detached ) )
		{
			break;
		}

		HUB_DELAY_MS( 10 );
	}
	while ( HUB_Uptime( usbbase ) < in->ControlDeadline );

	return ( ( ! error ) && ( status->wPortStatus & PORTSTATF_Connection ) &&
		( status->wPortStatus & PORTSTATF_Enable ) && ( ! ( status->wPortStatus & PORTSTATF_Reset ) ) &&
		( ! ( status->wPortChange & PORTCHGF_Connection ) ) );
}

// --

SEC_CODE U32
HUB_CSR_Resume( struct USBBase *usbbase, struct intern *in, struct RealFunctionNode *fn,
	U32 port, struct USB2_PortStatus *status )
{
	const struct USB2_Device_Desc *desc;

	U64 deadline;
	S32 suspendError;
	S32 resumeError;
	U32 ready;

	desc = fn->fkt_DeviceDescriptor;
	ready = FALSE;
	resumeError = USB2Err_Host_Timeout;

	if ( ( fn->fkt_Speed != USBSPEED_Full ) || ( LE_SWAP16( desc->VendorID ) != 0x0a12 ) ||
		( LE_SWAP16( desc->DeviceID ) != 0x0001 ) || ( LE_SWAP16( desc->DeviceVers ) != 0x8891 ) ||
		( desc->DeviceClass != USBCLASS_Wireless_Controller ) || ( desc->DeviceSubClass != 1 ) || ( desc->DeviceProtocol != 1 ) )
	{
		return ( TRUE );
	}

	if ( ( HUB_Port_Is_Super( in, status ) ) ||
		( ( ! in->Function->fkt_Tier ) &&
		  ( ( ( ! in->HCDNode->hn_IsOHCI ) && ( in->HCDNode->hn_HCDType != HCDTYPE_UHCI ) ) ||
		    ( ! in->HCDNode->HCD_Functions.Port_Set_Suspend ) ||
		    ( ! in->HCDNode->HCD_Functions.Port_Clr_Suspend ) ) ) )
	{
		usbbase->usb_IExec->DebugPrintF( "USB HUB: CSR 0A12:0001 rev 8891 port %lu has no USB2 suspend/resume path\n", port );

		return ( TRUE );
	}

	if ( ( ! ( status->wPortStatus & PORTSTATF_Enable ) ) ||
		( status->wPortStatus & ( PORTSTATF_Reset | PORTSTATF_Suspend ) ) )
	{
		return ( FALSE );
	}

	in->ControlDeadline = HUB_Uptime( usbbase ) + 500000;

	suspendError = HUB__Port_Feature_Set( usbbase, in, port, PORT_SUSPEND );

	// Even a timed-out control request may have put the port into suspend.
	in->ControlDeadline = HUB_Uptime( usbbase ) + 500000;

	if ( ! ReadPort( usbbase, in, port, status ) )
	{
		goto done;
	}

	if ( ! ( status->wPortStatus & PORTSTATF_Suspend ) )
	{
		usbbase->usb_IExec->DebugPrintF( "USB HUB: CSR 0A12:0001 rev 8891 port %lu did not suspend (%ld)\n", port, suspendError );

		ready = TRUE;
		goto done;
	}

	// CSR clones can leave bulk IN silent until the USB port has slept once.
	HUB_DELAY_MS( 200 );

	deadline = HUB_Uptime( usbbase ) + 500000;
	in->ControlDeadline = deadline;

	// Only send resume while the original device is still connected.
	while ( ReadPort( usbbase, in, port, status ) )
	{
		if ( ! ( status->wPortStatus & PORTSTATF_Suspend ) )
		{
			HUB_DELAY_MS( 10 );

			ready = ( ReadPort( usbbase, in, port, status ) ) && ( ! ( status->wPortStatus & PORTSTATF_Suspend ) );
			break;
		}

		if ( resumeError )
		{
			in->ControlDeadline = MIN( deadline, HUB_Uptime( usbbase ) + 100000 );

			resumeError = HUB__Port_Feature_Clr( usbbase, in, port, PORT_SUSPEND );

			in->ControlDeadline = deadline;
		}

		// Avoid repeating a successful request while the hub drives resume signaling.
		HUB_DELAY_MS( 20 );
	}

#ifndef USB2_QUIET
	if ( ready )
	{
		usbbase->usb_IExec->DebugPrintF( "USB HUB: CSR 0A12:0001 rev 8891 port %lu suspend/resume confirmed\n", port );
	}
#endif

done:
	in->ControlDeadline = 0;

	if ( ! ready )
	{
		usbbase->usb_IExec->DebugPrintF( "USB HUB: CSR 0A12:0001 rev 8891 port %lu suspend/resume not confirmed\n", port );
	}

	return ( ready );
}

// --
