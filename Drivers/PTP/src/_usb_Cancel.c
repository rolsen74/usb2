
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

S32
_usb_Cancel( struct USB_Struct *us, S32 responder )
{
	struct USB2IFace *usb;

	U8 cancel[6];
	U8 status[12];
	U32 actual;
	U32 length;
	U32 code;
	U32 offset;
	U32 attempt;
	U32 transaction;
	U32 endpoint;

	usb = us->us_StartMsg->IUSB2;

	if ( ! responder )
	{
		transaction = us->us_ActiveTransaction;
		cancel[0] = 1;
		cancel[1] = 0x40;
		cancel[2] = transaction;
		cancel[3] = transaction >> 8;
		cancel[4] = transaction >> 16;
		cancel[5] = transaction >> 24;

		if ( _usb_Class_Request( us, PTP_USB_Cancel, FALSE, cancel, sizeof( cancel ) ) != sizeof( cancel ) )
		{
			return ( FALSE );
		}
	}

	for ( attempt = 0; attempt < 8; attempt++ )
	{
		_usb_Loop_Stack( us );

		if ( us->us_Detached )
		{
			break;
		}

		actual = _usb_Class_Request( us, PTP_USB_GetDeviceStatus, TRUE, status, sizeof( status ) );

		if ( ( actual < 4 ) || ( actual > sizeof( status ) ) )
		{
			break;
		}

		length = status[0] | ( (U32) status[1] << 8 );
		code = status[2] | ( (U32) status[3] << 8 );

		if ( ( length != actual ) || ( length & 1 ) )
		{
			break;
		}

		if ( code == PTP_Response_OK )
		{
			// A stalled resource also needs its host-side halt cleared.
			return ( ! responder );
		}

		if ( ( code == PTP_Response_TransactionCancelled ) && ( responder ) && ( length > 4 ) )
		{
			// Implementations encode each returned endpoint address as a
			// little-endian word or dword. Zero high words are padding here.
			for ( offset = 4; offset < length; offset += 2 )
			{
				endpoint = status[offset] | ( (U32) status[offset + 1] << 8 );

				if ( endpoint == us->us_BulkInAddress )
				{
					if ( ! usb->USB2_EPRes_Destall( us->us_Res_BulkIn ) )
					{
						return ( FALSE );
					}
				}
				else if ( endpoint == us->us_BulkOutAddress )
				{
					if ( ! usb->USB2_EPRes_Destall( us->us_Res_BulkOut ) )
					{
						return ( FALSE );
					}
				}
				else if ( endpoint )
				{
					return ( FALSE );
				}
			}

			responder = FALSE;
		}
		else if ( ( code != PTP_Response_Busy ) && ( code != PTP_Response_TransactionCancelled ) )
		{
			break;
		}

		Delay( 5 );
	}

	return ( FALSE );
}

// --
