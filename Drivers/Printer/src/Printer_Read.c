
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
Printer_Read( struct PrinterUnit *unit, struct IOStdReq *request )
{
	struct USB2_IORequest *io;

	if ( ! unit->unit_Bulk_Rx_Resource )
	{
		request->io_Error = IOERR_NOCMD;
	}
	else if ( ( ! request->io_Data ) || ( ! request->io_Length ) )
	{
		request->io_Error = IOERR_BADLENGTH;
	}
	else if ( ( unit->unit_Dot4_Active ) && ( ! request->io_Error ) )
	{
		unit->unit_Dot4_Request = request;

		Dot4_Schedule( unit );

		return;
	}
	else if ( ! request->io_Error )
	{
		io = unit->unit_Bulk_Rx_Resource->IORequests[0];
		io->io_Command = CMD_READ;
		io->io_Data = request->io_Data;
		io->io_Length = request->io_Length;
		io->io_Actual = 0;
		io->io_AllowShortPackets = TRUE;
		unit->unit_ReadRequest = request;

		SendIO( (PTR) io );

		return;
	}

	Printer_Reply( unit, (PTR) request );

	Signal( FindTask( NULL ), unit->unit_PRT_Begin_MsgPortBit );
}

// --

void
Printer_ReadComplete( struct PrinterUnit *unit )
{
	struct USB2_IORequest *io;
	struct IOStdReq *request;

	request = unit->unit_ReadRequest;

	if ( ! request )
	{
		return;
	}

	io = (PTR) GetMsg( unit->unit_Bulk_Rx_Resource->MsgPort );

	if ( ! io )
	{
		return;
	}

	unit->unit_ReadRequest = NULL;
	request->io_Actual = io->io_Actual;
	request->io_Error = io->io_Error ? ParErr_LineErr : 0;

	if ( io->io_Error == USB2Err_Device_Detached )
	{
		unit->unit_Detached = TRUE;
		request->io_Error = ParErr_NotOpen;
	}
	else if ( io->io_Error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( unit->unit_Bulk_Rx_Resource );
	}

	io->io_Data = NULL;

	Printer_Reply( unit, (PTR) request );

	Signal( FindTask( NULL ), unit->unit_PRT_Begin_MsgPortBit );
}

// --

void
Printer_ReadStop( struct PrinterUnit *unit )
{
	struct USB2_IORequest *io;
	struct IOStdReq *request;

	request = unit->unit_ReadRequest;

	if ( ! request )
	{
		return;
	}

	io = unit->unit_Bulk_Rx_Resource->IORequests[0];

	AbortIO( (PTR) io );

	WaitIO( (PTR) io );

	unit->unit_ReadRequest = NULL;
	io->io_Data = NULL;
	request->io_Actual = io->io_Actual;
	request->io_Error = ParErr_NotOpen;

	Printer_Reply( unit, (PTR) request );
}

// --
