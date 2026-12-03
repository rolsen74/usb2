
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
FreeIONode( struct devUnit *unit, struct IONode *node )
{
	struct IOSana2Req *request;

	U32 index;

	if ( node->Active )
	{
		IExec->AbortIO( (PTR) node->USBRequest );

		IExec->WaitIO( (PTR) node->USBRequest );
	}

	for( index = 0; index < node->TxCount; index++ )
	{
		request = node->TxFrames[index].Request;
		request->ios2_Req.io_Error = IOERR_ABORTED;
		request->ios2_WireError = S2WERR_GENERIC_ERROR;

		ReplySanaRequest( unit, request );
	}

	IExec->FreeVec( node );
}

// --
