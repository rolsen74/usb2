
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#include "cmd_0009_PDQuery.c"
#include "cmd_8000_GetDeviceID.c"

static S32
__myProcess_Main_BeginIO( struct PrinterUnit *unit )
{
	struct IORequest *ioreq;
	struct IOExtPar *pario;
	struct IOStdReq *request;

	U32 index;

	if ( ( unit->unit_JobCommand ) || ( unit->unit_ReadRequest ) ||
		( ( unit->unit_Dot4_Request ) && ( unit->unit_Dot4_Request->io_Command == USB2PRINTER_CMD_READ_BACK ) ) )
	{
		return ( FALSE );
	}

	for ( index = 0 ; index < 32 ; index++ )
	{
		ioreq = (PTR) GetMsg( unit->unit_PRT_Begin_MsgPort );

		if ( ! ioreq )
		{
			return ( TRUE );
		}

		ioreq->io_Error = 0;

		if ( ioreq->io_Message.mn_Length < sizeof( struct IOStdReq ) )
		{
			ioreq->io_Error = IOERR_BADLENGTH;

			Printer_Reply( unit, (PTR) ioreq );

			continue;
		}

		if ( ioreq->io_Message.mn_Length >= sizeof( struct IOExtPar ) )
		{
			pario = (PTR) ioreq;
			pario->io_Status = 0;
		}

		if ( ( unit->unit_Detached ) || ( ioreq->io_Flags & IOPARF_ABORT ) )
		{
			ioreq->io_Error = ( ioreq->io_Flags & IOPARF_ABORT ) ? IOERR_ABORTED : ParErr_NotOpen;

			Printer_Reply( unit, (PTR) ioreq );

			continue;
		}

		switch( ioreq->io_Command )
		{
			case CMD_WRITE:
			{
				if ( unit->unit_JobError )
				{
					ioreq->io_Error = unit->unit_JobError;

					Printer_Reply( unit, (PTR)ioreq );

					break;
				}

				if ( unit->unit_Buffer_Size )
				{
					Cmd_Write_Buffer( unit, (PTR) ioreq );
				}
				else
				{
					Cmd_Write_Direct( unit, (PTR) ioreq );
				}

				break;
			}

			case PDCMD_QUERY:
			{
				if ( ioreq->io_Message.mn_Length < sizeof( struct IOExtPar ) )
				{
					ioreq->io_Error = IOERR_BADLENGTH;

					Printer_Reply( unit, ioreq );

					break;
				}

				Cmd_PDQuery( unit, (PTR) ioreq );

				Signal( FindTask( NULL ), unit->unit_PRT_Begin_MsgPortBit );

				return ( FALSE );
			}

			case USB2PRINTER_CMD_GET_DEVICE_ID:
			{
				Cmd_GetDeviceID( unit, (PTR) ioreq );

				Signal( FindTask( NULL ), unit->unit_PRT_Begin_MsgPortBit );

				return ( FALSE );
			}

			case USB2PRINTER_CMD_DRAIN:
			case USB2PRINTER_CMD_SOFT_RESET:
			case USB2PRINTER_CMD_READ_BACK:
			{
				if ( ( ioreq->io_Command == USB2PRINTER_CMD_SOFT_RESET ) && ( unit->unit_Dot4_Active ) )
				{
					ioreq->io_Error = IOERR_NOCMD;

					Printer_Reply( unit, ioreq );

					break;
				}

				request = (PTR) ioreq;

				if ( ( ( ioreq->io_Command == USB2PRINTER_CMD_SOFT_RESET ) &&
					( ( request->io_Data ) || ( request->io_Length ) ) ) ||
					( ( ioreq->io_Command == USB2PRINTER_CMD_DRAIN ) &&
						( ( request->io_Data ) || ( request->io_Length > 1 ) ) ) ||
					( ( ioreq->io_Command == USB2PRINTER_CMD_READ_BACK ) &&
						( ( ! request->io_Data ) || ( ! request->io_Length ) || ( request->io_Length > USB2PRINTER_READ_MAX ) ) ) )
				{
					ioreq->io_Error = IOERR_BADLENGTH;

					Printer_Reply( unit, ioreq );

					break;
				}

				if ( ( ioreq->io_Command == USB2PRINTER_CMD_READ_BACK ) && ( ! unit->unit_Bulk_Rx_Resource ) )
				{
					ioreq->io_Error = IOERR_NOCMD;

					Printer_Reply( unit, ioreq );

					break;
				}

				unit->unit_JobCommand = request;

				return ( FALSE );
			}

			default:
			{
				USBINFO( "Unknown Command (%ld) -- This should really not chould happen", ioreq->io_Command );

				ioreq->io_Error = IOERR_NOCMD;

				Printer_Reply( unit, (PTR) ioreq );

				break;
			}
		}
	}

	Signal( FindTask( NULL ), unit->unit_PRT_Begin_MsgPortBit );

	return ( FALSE );
}

// --
