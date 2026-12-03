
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
Printer_Reset( struct PrinterUnit *unit, struct IOStdReq *request )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 error;

	if ( ( request->io_Data ) || ( request->io_Length ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		return;
	}

	resource = unit->unit_USB_Register->Res_Control;
	io = resource->IORequests[0];
	setup = resource->SetupData;
	setup->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = USBPRT_REQC_SOFT_RESET;
	setup->Value = 0;
	setup->Index = LE_SWAP16( unit->unit_USB_Interface->IFC_Num );
	setup->Length = 0;
	io->io_Command = CMD_WRITE;
	io->io_Data = NULL;
	io->io_Length = 0;
	io->io_TimeOut = 2000000;

	error = Printer_ControlIO( unit, (PTR) request );

	if ( error == USB2Err_Host_Stall )
	{
		// USB Printer Class 1.0 used the Other recipient for SOFT_RESET.
		setup->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Other;

		error = Printer_ControlIO( unit, (PTR) request );
	}

	request->io_Error = ParErr_LineErr;

	if ( error == USB2Err_Device_Detached )
	{
		unit->unit_Detached = TRUE;
		request->io_Error = ParErr_NotOpen;

		return;
	}

	if ( ( error ) || ( ! USB2_EPRes_Destall( unit->unit_Bulk_Tx_Resource ) ) ||
		( ( unit->unit_Bulk_Rx_Resource ) && ( ! USB2_EPRes_Destall( unit->unit_Bulk_Rx_Resource ) ) ) )
	{
		if ( ! unit->unit_JobError )
		{
			unit->unit_JobError = ParErr_LineErr;
		}

		return;
	}

	unit->unit_JobHasData = FALSE;
	unit->unit_JobCancelled = FALSE;
	unit->unit_JobError = 0;
	request->io_Error = 0;
}

// --
