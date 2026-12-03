
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Serial_Cmd_Encapsulated( struct SerialContext *ctx, struct SerialUnit *unit, struct IOExtSer *ioreq )
{
	struct IOStdReq *request;

	U8 type;
	U8 code;
	U16 interface;
	S32 actual;
	BOOL read;

	request = &ioreq->IOSer;
	request->io_Actual = 0;

	if ( ! unit->ACM )
	{
		request->io_Error = IOERR_NOCMD;

		Serial_Reply( ctx, ioreq );

		return;
	}

	if ( ( ! request->io_Data ) || ( ! request->io_Length ) || ( request->io_Length > 0xffffU ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		Serial_Reply( ctx, ioreq );

		return;
	}

	read = request->io_Command == USB2SERIAL_CMD_GET_ENCAPSULATED_RESPONSE;
	type = REQTYPE_Class | REQTYPE_Interface | ( read ? REQTYPE_Read : REQTYPE_Write );
	code = read ? 0x01 : 0x00;
	interface = unit->StartMsg->InterfaceDescriptor->InterfaceNumber;

	actual = Serial_ControlTransfer( unit, type, code, 0, interface, request->io_Data, request->io_Length, read );

	if ( actual < 0 )
	{
		request->io_Error = SerErr_DevBusy;

		Serial_Reply( ctx, ioreq );

		return;
	}

	Disable();

	if ( ! ( request->io_Flags & IOSERF_ABORT ) )
	{
		request->io_Actual = actual;
	}

	Serial_Reply( ctx, ioreq );

	Enable();
}

// --
