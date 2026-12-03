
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
Serial_Cmd_GetLineCoding( struct SerialContext *ctx, struct SerialUnit *unit, struct IOExtSer *ioreq )
{
	struct USB2SerialLineCoding coding;
	struct IOStdReq *request;

	U8 bytes[7];
	U16 interface;

	request = &ioreq->IOSer;
	request->io_Actual = 0;

	if ( ( ! unit->ACM ) || ( ! ( unit->ACMCapabilities & SERIAL_ACM_LINE ) ) )
	{
		request->io_Error = IOERR_NOCMD;

		Serial_Reply( ctx, ioreq );

		return;
	}

	if ( ( ! request->io_Data ) || ( request->io_Length != sizeof( coding ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		Serial_Reply( ctx, ioreq );

		return;
	}

	interface = unit->StartMsg->InterfaceDescriptor->InterfaceNumber;

	if ( ! Serial_Control( ctx, unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x21, 0, interface, bytes, sizeof( bytes ) ) )
	{
		request->io_Error = SerErr_DevBusy;

		Serial_Reply( ctx, ioreq );

		return;
	}

	coding.Baud = bytes[0] | ( (U32) bytes[1] << 8 ) | ( (U32) bytes[2] << 16 ) | ( (U32) bytes[3] << 24 );
	coding.StopBits = bytes[4];
	coding.Parity = bytes[5];
	coding.DataBits = bytes[6];
	coding.Reserved = 0;

	Disable();

	if ( ! ( request->io_Flags & IOSERF_ABORT ) )
	{
		CopyMem( &coding, request->io_Data, sizeof( coding ) );

		request->io_Actual = sizeof( coding );
	}

	Serial_Reply( ctx, ioreq );

	Enable();
}

// --
