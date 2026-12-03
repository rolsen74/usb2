
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Serial_ACM_SetControlLine( struct SerialContext *ctx, struct SerialUnit *unit, U16 state )
{
	U16 interface;

	interface = unit->StartMsg->InterfaceDescriptor->InterfaceNumber;

	return ( Serial_Control( ctx, unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x22, state, interface, NULL, 0 ) );
}

// --

SEC_CODE void
Serial_Cmd_SetControlLine( struct SerialContext *ctx, struct SerialUnit *unit, struct IOExtSer *ioreq )
{
	struct IOStdReq *request;

	U16 state;

	request = &ioreq->IOSer;
	request->io_Actual = 0;

	if ( ( ! unit->ACM ) || ( ! ( unit->ACMCapabilities & SERIAL_ACM_LINE ) ) )
	{
		request->io_Error = IOERR_NOCMD;

		Serial_Reply( ctx, ioreq );

		return;
	}

	if ( ( ! request->io_Data ) || ( request->io_Length != sizeof( state ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		Serial_Reply( ctx, ioreq );

		return;
	}

	CopyMem( request->io_Data, &state, sizeof( state ) );

	if ( state & ~SERIAL_ACM_CONTROL_DEFAULT )
	{
		request->io_Error = SerErr_InvParam;
	}
	else if ( ! Serial_ACM_SetControlLine( ctx, unit, state ) )
	{
		request->io_Error = SerErr_DevBusy;
	}

	Serial_Reply( ctx, ioreq );
}

// --
