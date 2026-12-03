
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"
#include <dos/dos.h>

// --

S32
AV_Submit( struct USB2AVIFace *Self, const struct USB2_AVInfo *target, struct AVRequest *request )
{
	struct AVDriver *base;
	struct AVFunction *av;
	struct Node *node;
	struct MsgPort *reply;

	U32 signals;
	U32 mask;
	S32 queued;

	reply = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		return ( USB2_AV_NO_MEMORY );
	}

	base = (PTR) Self->Data.LibBase;
	request->Message.mn_ReplyPort = reply;
	request->Message.mn_Length = sizeof( *request );
	request->Result = USB2_AV_NO_FUNCTION;
	queued = FALSE;

	IExec->ObtainSemaphore( &base->Lock );

	for ( node = IExec->GetHead( &base->Functions ); node; node = IExec->GetSucc( node ) )
	{
		av = (PTR) node;

		if ( ( av->Info.FunctionID == target->FunctionID ) && ( av->Info.InterfaceNumber == target->InterfaceNumber ) )
		{
			IExec->PutMsg( av->Commands, &request->Message );

			queued = TRUE;

			break;
		}
	}

	IExec->ReleaseSemaphore( &base->Lock );

	if ( queued )
	{
		mask = ( 1UL << reply->mp_SigBit ) | SIGBREAKF_CTRL_C;

		while ( ! IExec->GetMsg( reply ) )
		{
			signals = IExec->Wait( mask );

			if ( signals & SIGBREAKF_CTRL_C )
			{
				__atomic_store_n( &request->Cancelled, TRUE, __ATOMIC_RELEASE );

				IExec->ObtainSemaphore( &base->Lock );

				for ( node = IExec->GetHead( &base->Functions ); node; node = IExec->GetSucc( node ) )
				{
					av = (PTR) node;

					if ( ( av->Info.FunctionID == target->FunctionID ) &&
						( av->Info.InterfaceNumber == target->InterfaceNumber ) )
					{
						IExec->Signal( av->Commands->mp_SigTask, 1UL << av->Commands->mp_SigBit );

						break;
					}
				}

				IExec->ReleaseSemaphore( &base->Lock );
			}
		}
	}

	IExec->FreeSysObject( ASOT_PORT, reply );

	return ( request->Result );
}

// --
