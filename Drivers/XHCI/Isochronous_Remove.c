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

SEC_CODE void
XHCI_Isochronous_Remove ( struct USB2_HCDNode * hn, struct RealRequest * req )
{
	if ( ( req->req_HCD.XHCI.Iso_Published ) && ( ! req->req_HCD.XHCI.Iso_Quiesced ) &&
		( ( ! req->req_HCD.XHCI.Finished ) || ( req->req_HCD.XHCI.Completion != XHCI_CC_SUCCESS ) ||
			( req->req_Public.io_Error == USB2Err_Host_IsoDiscontinuity ) ) )
	{
		XHCI_Endpoint_Recover( hn, req, req->req_HCD.XHCI.Completion );
	}
}

// --
