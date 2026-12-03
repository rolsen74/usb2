
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "EHCI.h"

// --

SEC_CODE S32
EHCI_Clear_TT( struct USB2_HCDNode *hn, struct RealRequest *ioreq )
{
	struct USB2_EndPointNode *ep;
	struct RealFunctionNode *fn;
	struct RealFunctionNode *hub;

	S32 error;
	U32 port;

	ep = ioreq->req_EndPoint;
	fn = ioreq->req_Function;
	error = ioreq->req_Public.io_Error;

	if ( ( ! hn->hn_AcceptIO ) || ( fn->fkt_HCDGeneration != hn->hn_Generation ) || ( fn->fkt_Speed == USBSPEED_High ) ||
		( ( ep->ep_Type != EPATT_Type_Control ) && ( ep->ep_Type != EPATT_Type_Bulk ) ) ||
		( ( error != IOERR_ABORTED ) && ( error != USB2Err_Host_Timeout ) &&
		  ( error != USB2Err_Host_Overflow ) && ( error != USB2Err_Host_UnknownError ) &&
		  ( error != USB2Err_Host_HostError ) && ( error != USB2Err_Device_Detached ) ) )
	{
		return ( FALSE );
	}

	port = 0;

	hub = HCD_TT_Hub( fn, &port );

	// The integrated root translator has no hub-class clear request.
	if ( ( ! hub ) || ( ! hub->fkt_Tier ) || ( hub->fkt_Detach ) )
	{
		return ( FALSE );
	}

	if ( HCD_Clear_TT( hn, ioreq, hub, fn->fkt_Address, hub->fkt_HubMultiTT ? port : 1 ) )
	{
		return ( TRUE );
	}

	USB2_HCD_RequestReset( hn );

	return ( FALSE );
}

// --
