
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
NCM_QueueRxFrame( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMRxFrame frame;

	U32 queues;

	if ( ! unit->unit_NCMExtended )
	{
		request->ios2_Req.io_Error = S2ERR_NOT_SUPPORTED;
	}
	else if ( ( ! unit->unit_Running ) || ( ! unit->unit_Online ) )
	{
		request->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
		request->ios2_WireError = S2WERR_UNIT_OFFLINE;
	}
	else if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( frame ) ) )
	{
		request->ios2_Req.io_Error = S2ERR_BAD_ARGUMENT;
	}
	else
	{
		memcpy( & frame, request->ios2_Data, sizeof( frame ) );

		queues = MAX( 1, unit->unit_NCMRx.Queues );

		if ( ( frame.Version != USB2_NCM_RX_VERSION ) || ( ! frame.Buffer ) ||
			( frame.Capacity < NCM_ETH_HEADER ) || ( frame.Queue >= queues ) )
		{
			request->ios2_Req.io_Error = S2ERR_BAD_ARGUMENT;
		}
		else if ( ( unit->unit_NCMRx.Unknown ) || ( ! NCM_IsRXOwner( unit, request ) ) )
		{
			request->ios2_Req.io_Error = S2ERR_BAD_STATE;
		}
		else
		{
			unit->unit_NCMRx.RawReader = TRUE;

			QueueReadRequest( unit, request );

			return;
		}
	}

	ReplySanaRequest( unit, request );
}

// --
