
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

void
Handle_BulkOutMessages( struct devUnit *unit )
{
	struct USB2IFace *IUSB2;
	struct USB2_IORequest *usbio;
	struct IONode *node;
	struct TxFrame *entry;

	U32 index;
	U32 wire;
	S32 error;

	IUSB2 = unit->unit_IUSB2;

	while(( usbio = (PTR) IExec->GetMsg( unit->unit_USBBulkOut->MsgPort ) ))
	{
		node = usbio->io_UserData;

		IExec->Remove( & node->Node );

		node->Active = FALSE;
		error = 0;
		wire = S2WERR_GENERIC_ERROR;

#ifdef WIRED_TRACE_BULK
		if ( ! node->AbortError )
		{
			WIRED_TRACE_BULK( unit, usbio, FALSE );
		}
#endif

		if ( usbio->io_Error == USB2Err_Device_Detached )
		{
			unit->unit_Running = FALSE;
		}

		if ( node->AbortError )
		{
			error = node->AbortError;
			wire = node->AbortWire ? node->AbortWire : S2WERR_GENERIC_ERROR;
		}
		else if ( ! unit->unit_LinkUp )
		{
			error = S2ERR_OUTOFSERVICE;
			wire = S2WERR_UNIT_DISCONNECTED;
		}
		else if ( ( usbio->io_Error != USB2Err_NoError ) || ( usbio->io_Actual != usbio->io_Length ) )
		{
			error = S2ERR_TX_FAILURE;

			SignalSanaEvent( unit, S2EVENT_ERROR | S2EVENT_TX | S2EVENT_HARDWARE );

			if ( ( usbio->io_Error == USB2Err_Host_Stall ) && ( ! unit->unit_TxHalted ) )
			{
				unit->unit_TxHalted = ! IUSB2->USB2_EPRes_Destall( unit->unit_USBBulkOut );

				if ( unit->unit_TxHalted )
				{
					Sana2_AbortPendingWithReply( & unit->unit_TxList, NULL, NULL,
						S2ERR_TX_FAILURE, S2WERR_GENERIC_ERROR, ReplySanaRequest, unit );
				}
			}
		}

		for( index = 0; index < node->TxCount; index++ )
		{
			entry = &node->TxFrames[index];

			if ( error )
			{
				entry->Request->ios2_Req.io_Error = error;
				entry->Request->ios2_WireError = wire;
			}
#ifdef WIRED_ACCOUNT_TX
			else if ( WIRED_ACCOUNT_TX( entry ) )
#else
			else
#endif
			{
				unit->unit_PacketsSent++;

				Sana2_AccountType( & unit->unit_TrackedTypes, entry->Type,
					entry->Length - 14, FALSE, FALSE );

				UpdateThroughput( unit, entry->Length, 0 );
			}

			ReplySanaRequest( unit, entry->Request );

			entry->Request = NULL;
		}

		node->TxCount = 0;
		node->AbortError = 0;
		node->AbortWire = 0;

		IExec->AddTail( & unit->unit_USBBulkOutFreeList, & node->Node );
	}

	Schedule_TxIOReq( unit );
}

// --
