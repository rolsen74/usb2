
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "U2F.h"

#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>

// --

BOOL
U2F_Report( struct U2FDevice *device, BOOL read, U8 *report, U32 timeout )
{
	struct USB2_EPResource *endpoint;
	struct USB2_IORequest *io;

	S32 error;

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		return ( FALSE );
	}

	endpoint = read ? device->In : device->Out;
	io = endpoint->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = endpoint->Buffers[0];
	io->io_Length = U2F_REPORT_SIZE;
	io->io_AllowShortPackets = FALSE;
	io->io_TimeOut = timeout;

	if ( ! read )
	{
		memcpy( io->io_Data, report, U2F_REPORT_SIZE );
	}

	error = DoIO( (PTR) io );

	if ( ( error ) || ( io->io_Actual != U2F_REPORT_SIZE ) )
	{
		FPrintf( ErrorOutput(), "FIDO HID %s failed (%ld, %lu bytes).\n",
			read ? "IN" : "OUT", error, io->io_Actual );

		return ( FALSE );
	}

	if ( read )
	{
		memcpy( report, io->io_Data, U2F_REPORT_SIZE );
	}

	return ( TRUE );
}

// --
