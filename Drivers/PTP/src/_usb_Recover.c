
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
OpenSession( struct USB_Struct *us )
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

	if ( request.cm_Error )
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

	usb = us->us_StartMsg->IUSB2;

	_usb_Loop_Stack( us );

	if ( us->us_Detached )
	{
		return ( FALSE );
	}

	if ( ( us->us_SessionLost ) && ( OpenSession( us ) ) )
	{
		return ( TRUE );
	}

	if ( ( us->us_Detached ) || ( _usb_Class_Request( us, PTP_USB_DeviceReset, FALSE, NULL, 0 ) ) )
	{
		return ( FALSE );
	}

	if ( ( ! usb->USB2_EPRes_Destall( us->us_Res_BulkIn ) ) ||
		( ! usb->USB2_EPRes_Destall( us->us_Res_BulkOut ) ) )
	{
		return ( FALSE );
	}

	_usb_Loop_Stack( us );

	return ( ( ! us->us_Detached ) && ( OpenSession( us ) ) );
}

// --
