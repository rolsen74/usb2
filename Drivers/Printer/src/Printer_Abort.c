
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
Printer_Abort( struct PrinterUnit *unit )
{
	struct USB2_IORequest *usbio;
	struct IOStdReq *request;
	struct IOStdReq *next;

	U32 index;

	Dot4_Abort( unit );

	if ( ( unit->unit_ReadRequest ) && ( unit->unit_ReadRequest->io_Flags & IOPARF_ABORT ) )
	{
		AbortIO( (PTR) unit->unit_Bulk_Rx_Resource->IORequests[0] );
	}

	if ( ( unit->unit_JobCommand ) && ( unit->unit_JobCommand->io_Flags & IOPARF_ABORT ) )
	{
		request = unit->unit_JobCommand;
		unit->unit_JobCommand = NULL;

		Printer_Reply( unit, (PTR) request );

		Signal( FindTask( NULL ), unit->unit_PRT_Begin_MsgPortBit );
	}

	for( index = 0; ( ! unit->unit_Buffer_Size ) && ( index < NR_of_TXs ); index++ )
	{
		usbio = unit->unit_Bulk_Tx_Active[index];

		if ( usbio )
		{
			request = usbio->io_UserData;

			if ( ( request ) && ( request->io_Flags & IOPARF_ABORT ) )
			{
				AbortIO( (PTR) usbio );
			}
		}
	}

	request = (PTR) GetHead( unit->unit_PAR_IOReq_WaitingList );

	while( request )
	{
		next = (PTR) GetSucc( (PTR) request );

		if ( request->io_Flags & IOPARF_ABORT )
		{
			Remove( (PTR) request );

			unit->unit_PAR_IOReq_WaitingCount--;
			request->io_Error = IOERR_ABORTED;

			Printer_Reply( unit, (PTR) request );
		}

		request = next;
	}
}

// --
