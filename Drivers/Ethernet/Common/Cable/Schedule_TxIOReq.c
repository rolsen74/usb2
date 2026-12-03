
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
Schedule_TxIOReq( struct devUnit *unit )
{
struct IOSana2Req *ioreq;
struct IONode *node;

	if ( ( ! unit->unit_Running ) || ( ! unit->unit_Online ) || ( ! unit->unit_LinkUp ) || ( unit->unit_TxHalted ) )
	{
		goto bailout;
	}

	while(( IExec->GetHead( & unit->unit_TxList )) && ( IExec->GetHead( & unit->unit_USBBulkOutFreeList )))
	{
		node = (APTR) IExec->RemHead( & unit->unit_USBBulkOutFreeList );

		SHOWMSG( "Starting TxNode = %p", node );

#ifdef WIRED_TX_BATCH
		if ( ( WIRED_TX_BATCH_ENABLED( unit ) ) && ( WIRED_TX_BATCH( unit, node ) ) )
		{
			IExec->AddTail( & unit->unit_USBBulkOutActiveList, & node->Node );

			continue;
		}

		if ( ! IExec->GetHead( & unit->unit_TxList ) )
		{
			IExec->AddTail( & unit->unit_USBBulkOutFreeList, & node->Node );

			break;
		}
#endif

		ioreq = (APTR) IExec->RemHead( & unit->unit_TxList );

		SHOWMSG( "TxList Node = %p", ioreq );

		if ( SendPacket( unit, node, ioreq ) )
		{
			IExec->AddTail( & unit->unit_USBBulkOutActiveList, & node->Node );
		}
		else
		{
			ReplySanaRequest( unit, (PTR) ioreq );

			IExec->AddTail( & unit->unit_USBBulkOutFreeList, & node->Node );
		}
	}

bailout:

}

// --
