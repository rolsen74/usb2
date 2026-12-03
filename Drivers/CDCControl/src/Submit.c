
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

S32
CDC_Submit( struct USB2CDCIFace *Self, const struct USB2_CDCInfo *target, struct CDCRequest *request )
{
	struct CDCDriver *base;
	struct CDCInterface *cdc;
	struct Node *node;
	struct MsgPort *reply;

	S32 queued;

	reply = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		return ( USB2_CDC_NO_MEMORY );
	}

	base = (PTR) Self->Data.LibBase;
	request->Message.mn_ReplyPort = reply;
	request->Message.mn_Length = sizeof( *request );
	request->Result = USB2_CDC_NO_FUNCTION;
	queued = FALSE;

	if ( request->Stream )
	{
		request->Stream->Client = IExec->FindTask( NULL );
		request->Stream->ClientBit = 1UL << reply->mp_SigBit;
	}

	IExec->ObtainSemaphore( &base->Lock );

	for ( node = IExec->GetHead( &base->Devices ); node; node = IExec->GetSucc( node ) )
	{
		cdc = (PTR) node;

		if ( ( cdc->Info.FunctionID == target->FunctionID ) && ( cdc->Info.InterfaceNumber == target->InterfaceNumber ) )
		{
			IExec->PutMsg( cdc->Commands, &request->Message );

			queued = TRUE;

			break;
		}
	}

	IExec->ReleaseSemaphore( &base->Lock );

	if ( queued )
	{
		if ( request->Stream )
		{
			CDC_ISOStreamClient( request );
		}
		else
		{
			IExec->WaitPort( reply );

			IExec->GetMsg( reply );
		}
	}

	IExec->FreeSysObject( ASOT_PORT, reply );

	return ( request->Result );
}

// --
