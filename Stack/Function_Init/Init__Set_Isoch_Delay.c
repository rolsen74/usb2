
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
__Set_Isoch_Delay( struct USBBase *usbbase, struct RealFunctionNode *fn,
	struct USB2_IORequest *ioreq, struct USB2_SetupData *setup )
{
	const struct RealFunctionNode *parent;

	const U8 *descriptor;
	U32 delay;
	U32 timeout;

	delay = 40;

	for ( parent = fn->fkt_Parent; ( parent ) && ( parent->fkt_Tier ); parent = parent->fkt_Parent )
	{
		descriptor = (PTR) parent->fkt_HUBDescriptor;

		if ( ( ! descriptor ) || ( descriptor[0] != 12 ) || ( descriptor[1] != DSCTYPE_SS_HUB ) )
		{
			return;
		}

		// 40 ns is the packet transmission delay for each additional link.
		delay += (U32) descriptor[8] + ( (U32) descriptor[9] << 8 ) + 40U;
	}

	timeout = ioreq->io_TimeOut;
	setup->RequestType = REQTYPE_Write | REQTYPE_Standard | REQTYPE_Device;
	setup->RequestCode = 0x31;
	setup->Value = LE_SWAP16( MIN( delay, 65535U ) );
	setup->Index = 0;
	setup->Length = 0;
	ioreq->io_Command = CMD_WRITE;
	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;
	ioreq->io_TimeOut = 250000;
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( *setup );

	IO_DO( ioreq );

	ioreq->io_TimeOut = timeout;

	if ( ioreq->io_Error )
	{
		USBDEBUG( "USB: Set Isochronous Delay failed on port %lu (%ld)", fn->fkt_PortNr, (S32) ioreq->io_Error );
	}
}

// --
