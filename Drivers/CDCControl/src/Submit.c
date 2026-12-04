
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include <dos/dos.h>

// --

S32
CDC_Submit( struct USB2CDCIFace *Self, const struct USB2_CDCInfo *target, struct CDCRequest *request )
{
	struct CDCDriver *base;
	struct CDCInterface *cdc;
	struct Node *node;
	struct MsgPort *reply;

	U32 signals;
	S32 queued;
	S32 cancel_read;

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
	cancel_read = FALSE;

	if ( ( request->Command.Operation == USB2_CDC_RECEIVE ) ||
		( request->Command.Operation == USB2_CDC_WRAPPER_RECEIVE ) )
	{
		IExec->InitSemaphore( &request->CancelLock );
	}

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
			cancel_read = ( ( cdc->Info.SubClass == 0x0b ) && ( request->Command.Operation == USB2_CDC_RECEIVE ) ) ||
				( request->Command.Operation == USB2_CDC_WRAPPER_RECEIVE );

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
		else if ( cancel_read )
		{
			signals = ( 1UL << reply->mp_SigBit ) | SIGBREAKF_CTRL_C;

			while ( ! IExec->GetMsg( reply ) )
			{
				if ( IExec->Wait( signals ) & SIGBREAKF_CTRL_C )
				{
					IExec->ObtainSemaphore( &request->CancelLock );

					request->Cancelled = TRUE;

					if ( request->ReadWorker )
					{
						IExec->Signal( request->ReadWorker, request->ReadWorkerBit );
					}

					IExec->ReleaseSemaphore( &request->CancelLock );
				}
			}

			if ( ( request->Cancelled ) && ( request->Result == USB2_CDC_IO_ERROR ) )
			{
				request->Result = USB2_CDC_CANCELLED;
			}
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
