
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE static void
__myHandle_WatchDog ( struct USBBase * usbbase, struct USB2_HCDNode * hn )
{
	struct RealFunctionNode * fn;
	struct RealRequest *	  ioreq;
	struct Node *			  n;
	struct USB2_EndPointNode * ep;

	S32 single_packet;

	TASK_NAME_ENTER ( "HCD : __myHandle_WatchDog" );

	// Handle Any IORequest in MsgPort List, they should be done
	while ( ( n = MSGPORT_GETMSG ( &hn->hn_WatchDog_MsgPort ) ) )
	{
		ioreq = (PTR)n->ln_Name;

#ifdef DO_DEBUG

		if ( IOREQUEST_VALID ( ioreq ) != VSTAT_Okay )
		{
			USBPANIC ( "__myHandle_WatchDog : Invalid IOReq %p", ioreq );
		}

#endif

		USBDEBUG ( "IORequest %p timeout", ioreq );

		fn = ioreq->req_Function;

#ifdef DO_DEBUG

		if ( FUNCTION_VALID ( fn ) != VSTAT_Okay )
		{
			USBPANIC ( "__myHandle_WatchDog : Invalid Function %p", fn );
		}

#endif

		if ( FUNCTION_LOCK ( fn ) != LSTAT_Okay )
		{
			continue;
		}

		SEMAPHORE_OBTAIN ( &fn->fkt_Semaphore );

		// The timer message was already taken from its reply port.
		ioreq->req_TimerAdded = FALSE;

		ep = ioreq->req_EndPoint;
		single_packet = ( ioreq->req_PublicStat == IORS_HCD_Active ) && ( ioreq->req_Public.io_Command == CMD_READ )
			&& ( ioreq->req_Public.io_Length <= ep->ep_MaxPacketSize )
			&& ( ( ep->ep_Type == EPATT_Type_Bulk ) || ( ep->ep_Type == EPATT_Type_Interrupt ) );

		// Preserve a completed short packet or ZLP if the timer ran first.
		if ( ( ( single_packet ) || ( ( ( hn->hn_IsEHCI ) || ( hn->hn_HCDType == HCDTYPE_UHCI ) ||
					( hn->hn_HCDType == HCDTYPE_XHCI ) )
				 && ( ep->ep_Type == EPATT_Type_Isochronous ) ) ) && ( HCD_TRANSFER_CHECK ( hn, ioreq, FALSE ) ) )
		{
			SEMAPHORE_RELEASE ( &fn->fkt_Semaphore );

			FUNCTION_UNLOCK ( fn );

			continue;
		}

		USBERROR ( "1345 timeout : timeout val %lu", ioreq->req_Public.io_TimeOut );
		if ( ioreq->req_Public.io_Error != USB2Err_Host_IsoDiscontinuity )
		{
			ioreq->req_Public.io_Error = USB2Err_Host_Timeout;
		}

		HCD_TRANSFER_CHECK ( hn, ioreq, TRUE );

		SEMAPHORE_RELEASE ( &fn->fkt_Semaphore );

		FUNCTION_UNLOCK ( fn );
	}

	TASK_NAME_LEAVE ();
}

// --
