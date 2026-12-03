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
Discard( struct XHCI_Ring *ring, U32 first, U32 initial_cycle )
{
	U32 index;
	U32 cycle;

	index = first;
	cycle = initial_cycle;

	// No staged TRB is reachable while the first TRB's cycle bit is inverted.
	while ( index != ring->Enqueue )
	{
		ring->TRBs[index].Control = LE_SWAP32( cycle ^ XHCI_TRB_CYCLE );
		index++;

		if ( index == XHCI_RING_TRBS - 1 )
		{
			ring->TRBs[index].Control = LE_SWAP32( cycle ^ XHCI_TRB_CYCLE );
			cycle ^= XHCI_TRB_CYCLE;
			index = 0;
		}
	}

	ring->Enqueue = first;
	ring->Cycle = initial_cycle;
	ring->Unpublished = NULL;

	XHCI_Sync();
}

// --

SEC_CODE void
XHCI_Isochronous_Add ( struct USB2_HCDNode * hn, struct RealRequest * req )
{
	struct XHCI_State * state;
	struct USBBase *usbbase;
	struct XHCI_Ring *ring;
	struct XHCI_Slot *slot;

	U32 first;
	U32 dci;

	state = hn->hn_HCD.XHCI.State;
	usbbase = hn->hn_USBBase;
	slot = req->req_HCD.XHCI.Slot;

	if ( ! slot )
	{
		return;
	}

	dci = req->req_HCD.XHCI.EndPoint;
	ring = &slot->EndPoints[dci];

	if ( req->req_HCD.XHCI.Iso_Scheduled )
	{
		usbbase->usb_IExec->Disable();

		if ( ! XHCI_Isochronous_Window( hn, req->req_HCD.XHCI.Iso_First_Microframe, req->req_HCD.XHCI.Iso_Last_Microframe ) )
		{
			usbbase->usb_IExec->Enable();

			first = ( req->req_HCD.XHCI.First_TRB - ring->Physical ) / sizeof( struct XHCI_TRB );

			Discard( ring, first, req->req_HCD.XHCI.Iso_Enqueue_Cycle );

			req->req_Public.io_Error = USB2Err_Host_IsoDiscontinuity;

			TASK_SIGNAL( hn->hn_Task->tn_TaskAdr, state->Signal_Event.sig_Signal_Mask );

			return;
		}
	}

	req->req_HCD.XHCI.Iso_Published = TRUE;

	XHCI_Ring_Publish( ring );

	PCI_WRITELONG( state->Doorbells + slot->Slot_ID * 4, dci );

	if ( req->req_HCD.XHCI.Iso_Scheduled )
	{
		usbbase->usb_IExec->Enable();
	}
}

// --
