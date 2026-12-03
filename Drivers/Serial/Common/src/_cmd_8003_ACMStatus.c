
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
Serial_Cmd_ACMStatus( struct SerialContext *ctx, struct SerialUnit *unit, struct IOExtSer *ioreq )
{
	struct IOStdReq *request;

	request = &ioreq->IOSer;
	request->io_Actual = 0;

	if ( ( ! unit->ACM ) || ( ! unit->Interrupt ) )
	{
		request->io_Error = IOERR_NOCMD;

		Serial_Reply( ctx, ioreq );

		return;
	}

	if ( ( ! request->io_Data ) || ( request->io_Length != sizeof( unit->ACMStatus ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		Serial_Reply( ctx, ioreq );

		return;
	}

	Disable();

	if ( ! ( request->io_Flags & IOSERF_ABORT ) )
	{
		CopyMem( &unit->ACMStatus, request->io_Data, sizeof( unit->ACMStatus ) );

		request->io_Actual = sizeof( unit->ACMStatus );
	}

	Serial_Reply( ctx, ioreq );

	Enable();
}

// --
