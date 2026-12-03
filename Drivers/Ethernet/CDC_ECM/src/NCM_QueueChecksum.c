
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "Commands.h"

// --

void
NCM_QueueChecksum( struct devUnit *unit, struct IOSana2Req *request )
{
	U8 capability;

	capability = request->ios2_Req.io_Command == USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM ?
		NCM_TX_CAP_IP4 : NCM_TX_CAP_TRANSPORT;

	if ( ( ! unit->unit_NCMExtended ) || ( ! ( unit->unit_NCMTxChecksum & capability ) ) )
	{
		request->ios2_Req.io_Error = S2ERR_NOT_SUPPORTED;
		request->ios2_WireError = S2WERR_GENERIC_ERROR;
	}
	else if ( ! ( request->ios2_Req.io_Flags & SANA2IOF_RAW ) )
	{
		request->ios2_Req.io_Error = S2ERR_BAD_ARGUMENT;
		request->ios2_WireError = S2WERR_GENERIC_ERROR;
	}
	else
	{
		Cmd_Write( unit, request );

		return;
	}

	ReplySanaRequest( unit, request );
}

// --
