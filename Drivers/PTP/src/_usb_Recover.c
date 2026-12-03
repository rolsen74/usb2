
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static S32
OpenSession( struct USB_Struct *us, U32 next_id )
{
	struct CommandMessage request;

	us->us_TransactionID = 0;
	us->us_Session = FALSE;
	us->us_TransportFailed = FALSE;

	memset( &request, 0, sizeof( request ) );

	request.cm_Operation = PTP_Open_Session;
	request.cm_ParameterCount = 1;
	request.cm_Parameters[0] = 1;

	_usb_Transaction( us, &request );

	if ( ( next_id ) && ( request.cm_Response == PTP_Response_SessionAlreadyOpen ) &&
		( request.cm_ReplyCount == 1 ) && ( request.cm_Reply[0] == 1 ) &&
		( ! us->us_TransportFailed ) && ( us->us_CameraNode.cin_MTP ) )
	{
		// A matched response confirms the link is synchronized. Close once.
		us->us_Session = TRUE;
		us->us_TransactionID = next_id;

		memset( &request, 0, sizeof( request ) );

		request.cm_Operation = PTP_Close_Session;

		_usb_Transaction( us, &request );

		// On an ambiguous close, teardown must not issue another wire operation.
		us->us_Session = FALSE;

		if ( ( ! request.cm_ReplyCount ) &&
			( ( ! request.cm_Error ) || ( request.cm_Response == PTP_Response_SessionNotOpen ) ) )
		{
			return ( OpenSession( us, 0 ) );
		}

		return ( FALSE );
	}

	if ( ( request.cm_Error ) || ( request.cm_ReplyCount ) )
	{
		return ( FALSE );
	}

	us->us_Session = TRUE;
	us->us_SessionLost = FALSE;
	us->us_TransactionID = 1;

	return ( TRUE );
}

// --

S32
_usb_Recover( struct USB_Struct *us )
{
	struct USB2IFace *usb;
	struct USB2_IORequest *control;

	U32 next_id;
	U32 reset;

	usb = us->us_StartMsg->IUSB2;

	_usb_Loop_Stack( us );

	if ( us->us_Detached )
	{
		return ( FALSE );
	}

	next_id = us->us_TransactionID;

	if ( ( us->us_SessionLost ) && ( OpenSession( us, 0 ) ) )
	{
		return ( TRUE );
	}

	if ( us->us_Detached )
	{
		return ( FALSE );
	}

	reset = _usb_Class_Request( us, PTP_USB_DeviceReset, FALSE, NULL, 0 );

	control = us->us_Register->Res_Control->IORequests[0];

	if ( ( us->us_Detached ) || ( ( reset ) &&
		( ( ! us->us_CameraNode.cin_MTP ) || ( control->io_Error != USB2Err_Host_Stall ) ) ) )
	{
		return ( FALSE );
	}

	if ( ( ! usb->USB2_EPRes_Destall( us->us_Res_BulkIn ) ) ||
		( ! usb->USB2_EPRes_Destall( us->us_Res_BulkOut ) ) )
	{
		return ( FALSE );
	}

	_usb_Loop_Stack( us );

	return ( ( ! us->us_Detached ) && ( OpenSession( us, next_id ) ) );
}

// --
