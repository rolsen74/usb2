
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
NCM_DeliverRxFrame( struct devUnit *unit, struct USB2NCMRxFrame *meta, const U8 *packet, U32 length, const U8 *tag )
{
	struct USB2NCMRxFrame frame;
	struct IOSana2Req *request;

	PTR owner;
	U8 *buffer;

	owner = __atomic_load_n( & unit->unit_NCMRx.Owner, __ATOMIC_ACQUIRE );

	if ( ( ! owner ) || ( __atomic_load_n( & unit->unit_NCMRx.Released, __ATOMIC_ACQUIRE ) ) )
	{
		return;
	}

	for( request = (PTR) IExec->GetHead( & unit->unit_RxList ); request; request = (PTR) IExec->GetSucc( (PTR) request ) )
	{
		if ( ( request->ios2_Req.io_Command != USB2_ETH_CMD_NCM_RX_FRAME ) ||
			( request->ios2_BufferManagement != owner ) )
		{
			continue;
		}

		memcpy( & frame, request->ios2_Data, sizeof( frame ) );

		if ( frame.Queue != meta->Queue )
		{
			continue;
		}

		IExec->Remove( (PTR) request );

		meta->Version = frame.Version;
		meta->Capacity = frame.Capacity;
		meta->Buffer = frame.Buffer;
		meta->Length = length + ( tag ? NCM_VLAN_SIZE : 0 );
		buffer = frame.Buffer;

		if ( meta->Length > frame.Capacity )
		{
			request->ios2_Req.io_Error = S2ERR_MTU_EXCEEDED;
			request->ios2_WireError = S2WERR_BUFF_ERROR;
		}
		else if ( tag )
		{
			memcpy( buffer, packet, 12 );

			memcpy( buffer + 12, tag, NCM_VLAN_SIZE );

			memcpy( buffer + 16, packet + 12, length - 12 );
		}
		else
		{
			memcpy( buffer, packet, length );
		}

		memcpy( request->ios2_Data, meta, sizeof( *meta ) );

		ReplySanaRequest( unit, request );

		return;
	}
}

// --
