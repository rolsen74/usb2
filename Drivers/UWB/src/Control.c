
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/UWB.h"

// --

static struct UWBController *
FindController( struct UWBDriver *base, USB2_ID function, U8 interface )
{
	struct UWBController *controller;
	struct Node *node;

	for ( node = IExec->GetHead( &base->Controllers ); node; node = IExec->GetSucc( node ) )
	{
		controller = (PTR) node;

		if ( ( controller->Info.FunctionID == function ) && ( controller->Info.InterfaceNumber == interface ) )
		{
			return ( controller );
		}
	}

	return ( NULL );
}

// --

U32
UWB_Command( struct USB2UWBControlIFace *Self, USB2_ID function, U8 interface,
	const U8 *command, U32 length, U8 *reply, U32 capacity, U32 *actual, U32 timeoutMs )
{
	struct UWBController *controller;
	struct UWBRequest request;
	struct UWBDriver *base;
	struct MsgPort *port;

	if ( ( ! actual ) || ( ! command ) || ( length < 4 ) || ( length > USB2_UWB_MAX_MESSAGE ) ||
		( ( capacity ) && ( ! reply ) ) || ( timeoutMs > USB2_UWB_MAX_TIMEOUT_MS ) )
	{
		return ( USB2_UWB_BAD_ARGUMENT );
	}

	*actual = 0;
	base = (PTR) Self->Data.LibBase;

	port = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( USB2_UWB_NO_MEMORY );
	}

	request.Message.mn_Node.ln_Type = NT_MESSAGE;
	request.Message.mn_ReplyPort = port;
	request.Message.mn_Length = sizeof( request );
	request.Input = command;
	request.Output = reply;
	request.Length = length;
	request.Capacity = capacity;
	request.Actual = 0;
	request.Timeout = timeoutMs ? timeoutMs * 1000 : 2 * UWB_TRANSFER_TIMEOUT;
	request.Result = USB2_UWB_DETACHED;

	IExec->ObtainSemaphore( &base->Lock );

	controller = FindController( base, function, interface );

	if ( controller )
	{
		IExec->PutMsg( controller->Commands, &request.Message );
	}

	IExec->ReleaseSemaphore( &base->Lock );

	if ( controller )
	{
		IExec->WaitPort( port );

		IExec->GetMsg( port );
	}

	IExec->FreeSysObject( ASOT_PORT, port );

	*actual = request.Actual;

	return ( request.Result );
}

// --

U32
UWB_ReadEvent( struct USB2UWBControlIFace *Self, USB2_ID function, U8 interface,
	U8 *event, U32 capacity, U32 *actual )
{
	struct UWBController *controller;
	struct UWBEvent *record;
	struct UWBDriver *base;

	U32 result;

	if ( ( ! actual ) || ( ( capacity ) && ( ! event ) ) )
	{
		return ( USB2_UWB_BAD_ARGUMENT );
	}

	*actual = 0;
	base = (PTR) Self->Data.LibBase;
	result = USB2_UWB_DETACHED;

	IExec->ObtainSemaphore( &base->Lock );

	controller = FindController( base, function, interface );

	if ( controller )
	{
		result = USB2_UWB_NO_EVENT;

		if ( controller->EventLoss )
		{
			controller->EventLoss = FALSE;
			result = USB2_UWB_EVENT_LOSS;
		}
		else if ( controller->EventCount )
		{
			record = &controller->History[controller->EventHead];
			*actual = record->Length;
			result = USB2_UWB_SHORT_BUFFER;

			if ( capacity >= record->Length )
			{
				IExec->CopyMem( record->Data, event, record->Length );

				controller->EventHead = ( controller->EventHead + 1 ) % UWB_EVENT_COUNT;
				controller->EventCount--;
				result = USB2_UWB_OK;
			}
		}
	}

	IExec->ReleaseSemaphore( &base->Lock );

	return ( result );
}

// --
