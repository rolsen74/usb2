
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
Legacy_InterruptInput( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	return ( USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, target->Interface.IFC_Num,
		USB2Tag_EPRes_EndPointNr, target->InterruptIn, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, TAG_END ) );
}

// --

S32
Legacy_InterruptTransfer( struct USB2_EPResource *resource, U8 *data, U32 length, S32 read )
{
	struct USB2_IORequest *io;

	S32 error;

	io = resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = length;
	io->io_AllowShortPackets = read;
	io->io_TimeOut = LEGACY_TIMEOUT;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( resource );
	}

	return ( ( ( ! error ) && ( io->io_Actual <= length ) &&
		( ( read ) || ( io->io_Actual == length ) ) ) ? (S32) io->io_Actual : -1 );
}

// --

S32
Legacy_InterruptRead( struct USB2_EPResource *resource, U8 *data, U32 length )
{
	return ( Legacy_InterruptTransfer( resource, data, length, TRUE ) );
}

// --
