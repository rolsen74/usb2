/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "XHCI.h"

// --

SEC_CODE static void
RetireIsochronous( struct USB2_HCDNode *hn, struct RealRequest *req )
{
	struct USBBase *usbbase;
	struct XHCI_State *state;
	struct USB2_EndPointNode *ep;
	struct RealRequest *peer;

	usbbase = hn->hn_USBBase;
	state = hn->hn_HCD.XHCI.State;
	ep = req->req_EndPoint;
	peer = ep->ep_Request_Active == req ? ep->ep_Request_ActiveNext : ep->ep_Request_Active;
	req->req_HCD.XHCI.Iso_Quiesced = TRUE;

	if ( ( peer ) && ( peer->req_HCD.XHCI.Iso_Published ) )
	{
		// Stop Endpoint and Set TR Dequeue affect both batches on this ring.
		peer->req_HCD.XHCI.Iso_Quiesced = TRUE;

		if ( ( ( ! peer->req_HCD.XHCI.Finished ) || ( peer->req_HCD.XHCI.Completion != XHCI_CC_SUCCESS ) ) &&
			( ! peer->req_Public.io_Error ) )
		{
			peer->req_Public.io_Error = req->req_Function->fkt_Detach ?
				USB2Err_Device_Detached : USB2Err_Host_IsoDiscontinuity;
		}

		peer->req_HCD.XHCI.Finished = TRUE;

		TASK_SIGNAL( hn->hn_Task->tn_TaskAdr, state->Signal_Event.sig_Signal_Mask );
	}
}

// --

SEC_CODE void
XHCI_Endpoint_Recover ( struct USB2_HCDNode * hn, struct RealRequest * req, U32 completion )
{
	struct XHCI_Slot * slot;
	struct XHCI_Ring * ring;
	volatile U32 * context;

	U32 dci;
	U32 control;
	U32 state;
	U32 command;

	slot = req->req_HCD.XHCI.Slot;
	dci = req->req_HCD.XHCI.EndPoint;
	ring = &slot->EndPoints[dci];
	control = ( slot->Slot_ID << 24 ) | ( dci << 16 );
	context = (volatile U32 *)( (U8 *)slot->Output + dci * hn->hn_HCD.XHCI.State->Context_Size );

	XHCI_Sync ();

	state = LE_SWAP32 ( *context ) & 7;
	command = 0;

	// The output context can lag the transfer event that changed the state.
	if ( completion == XHCI_CC_TRB_ERROR )
	{
		state = XHCI_EP_ERROR;
	}
	else if ( ( completion == XHCI_CC_STALL ) ||
		( ( req->req_EndPoint->ep_Type != EPATT_Type_Isochronous ) &&
			( ( completion == XHCI_CC_USB_TRANSACTION ) || ( completion == XHCI_CC_BABBLE ) ||
				( completion == XHCI_CC_SPLIT_TRANSACTION ) ) ) )
	{
		state = XHCI_EP_HALTED;
	}

	if ( state == XHCI_EP_HALTED )
	{
		command = XHCI_TRB_RESET_EP;
	}
	else if ( state == XHCI_EP_RUNNING )
	{
		command = XHCI_TRB_STOP_EP;
	}
	else if ( state == XHCI_EP_DISABLED )
	{
		if ( req->req_EndPoint->ep_Type == EPATT_Type_Isochronous )
		{
			if ( req->req_Function->fkt_Detach )
			{
				RetireIsochronous( hn, req );
			}
			else
			{
				USB2_HCD_RequestReset( hn );
			}
		}

		return;
	}
	else if ( ( state != XHCI_EP_STOPPED ) && ( state != XHCI_EP_ERROR ) )
	{
		USB2_HCD_RequestReset ( hn );

		return;
	}

	if ( ( command ) && ( ! XHCI_Command ( hn, 0, 0, 0, XHCI_TRB_TYPE ( command ) | control, NULL ) ) )
	{
		USB2_HCD_RequestReset ( hn );

		return;
	}

	if ( ! XHCI_Command ( hn, ( ring->Physical + ring->Enqueue * sizeof ( struct XHCI_TRB ) ) | ring->Cycle,
		0, 0, XHCI_TRB_TYPE ( XHCI_TRB_SET_DEQUEUE ) | control, NULL ) )
	{
		USB2_HCD_RequestReset ( hn );

		return;
	}

	if ( req->req_EndPoint->ep_Type == EPATT_Type_Isochronous )
	{
		RetireIsochronous( hn, req );
	}
}

// --

SEC_CODE void
XHCI_Endpoint_Stop ( struct USB2_HCDNode * hn, struct RealRequest * req )
{
	if ( ( req->req_HCD.XHCI.Slot ) && ( req->req_HCD.XHCI.EndPoint ) &&
		( ! req->req_HCD.XHCI.Finished ) )
	{
		XHCI_Endpoint_Recover ( hn, req, 0 );
	}
}

// --
