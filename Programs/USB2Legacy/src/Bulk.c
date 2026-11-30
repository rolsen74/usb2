
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

struct USB2_EPResource *
Legacy_BulkEndpoint( struct USB2_Register *reg, U32 number, U8 endpoint )
{
	return ( USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EndPointNr, endpoint, USB2Tag_EPRes_EPType, EPATT_Type_Bulk, TAG_END ) );
}

// --

S32
Legacy_BulkTransferIO( struct USB2_EPResource *resource, U8 *buffer, U32 size, S32 read, U32 timeout )
{
	struct USB2_IORequest *io;

	S32 error;
	S32 actual;

	io = resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Length = size;
	io->io_Data = buffer;
	io->io_AllowShortPackets = read;
	io->io_TimeOut = timeout;

	error = DoIO( (PTR) io );

	actual = ( ( ! error ) && ( io->io_Actual <= size ) &&
		( ( read ) || ( io->io_Actual == size ) ) ) ? (S32) io->io_Actual : -1;

	io->io_Data = NULL;

	return ( actual );
}

// --

S32
Legacy_BulkTransferTimeout( struct USB2_EPResource *resource, U8 *buffer, U32 size, S32 read, U32 timeout )
{
	S32 actual;

	actual = Legacy_BulkTransferIO( resource, buffer, size, read, timeout );

	if ( resource->IORequests[0]->io_Error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( resource );
	}

	return ( actual );
}

// --

S32
Legacy_BulkTransfer( struct USB2_EPResource *resource, U8 *buffer, U32 size, S32 read )
{
	return ( Legacy_BulkTransferTimeout( resource, buffer, size, read, LEGACY_TIMEOUT ) );
}

// --
