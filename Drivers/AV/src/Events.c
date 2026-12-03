
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

#define AV_EVENT_COUNT 32
#define AV_EVENT_BYTES ( 2 * USB2_AV_MAX_PAYLOAD )

struct AVEvent
{
	struct Node Node;
	struct USB2_AVEvent Info;
	U32 Size;
	U8 Data[];
};

// --

static void
Remove( struct AVFunction *av, struct AVEvent *event )
{
	IExec->Remove( &event->Node );

	av->EventBytes -= event->Size;
	av->EventCount--;

	IExec->FreeVec( event );
}

// --

void
AV_ClearEvents( struct AVFunction *av )
{
	struct AVEvent *event;

	while ( ( event = (PTR) IExec->GetHead( &av->Events ) ) )
	{
		Remove( av, event );

		av->EventsDropped++;
	}
}

// --

void
AV_QueueEvent( struct AVFunction *av, const U8 *header, const U8 *data, U32 size )
{
	struct AVEvent *event;
	struct AVEvent *old;

	U32 flags;
	U32 address;
	U32 channels;

	flags = AV_Get32( header );

	address = AV_Get32( header + 4 );

	channels = AV_Get32( header + 8 );

	if ( ( ( flags & ( AV_VENDOR_BIT | 0x00f00000U ) ) == 0x00100000U ) && ( (U16) flags == 1 ) && ( ! channels ) && ( address == 1 ) &&
		( size == 8 ) && ( data[4] & 1 ) )
	{
		av->AVDDGeneration++;
	}

	if ( ( ( flags & ( AV_VENDOR_BIT | 0x00f00000U ) ) == 0x00100000U ) && ( av->StreamEntity ) && ( (U16) flags == av->StreamEntity ) &&
		( ! channels ) && ( address == 0x000b ) && ( size == 4 ) )
	{
		av->SelectorGeneration++;
	}

	while ( ( av->EventCount == AV_EVENT_COUNT ) || ( size > AV_EVENT_BYTES - av->EventBytes ) )
	{
		old = (PTR) IExec->GetHead( &av->Events );

		Remove( av, old );

		av->EventsDropped++;
	}

	event = IExec->AllocVecTags( sizeof( *event ) + size, AVT_ClearWithValue, 0, TAG_END );

	if ( ! event )
	{
		av->EventsDropped++;

		return;
	}

	event->Info.Address.Entity = flags;
	event->Info.Address.Type = ( flags >> 16 ) & 15;
	event->Info.Address.Property = ( flags >> 20 ) & 15;
	event->Info.Vendor = ( flags & AV_VENDOR_BIT ) != 0;
	event->Info.Address.Selector = address;
	event->Info.Address.OutputChannel = address >> 16;
	event->Info.Address.InputChannel = channels;
	event->Info.Address.InputPin = channels >> 16;
	event->Size = size;

	if ( size )
	{
		IExec->CopyMem( data, event->Data, size );
	}

	IExec->AddTail( &av->Events, &event->Node );

	av->EventBytes += size;
	av->EventCount++;
}

// --

S32
AV_DequeueEvent( struct AVFunction *av, struct AVRequest *request )
{
	struct AVEvent *event;

	if ( ( ! av->Active ) && ( ! AV_Open( av ) ) )
	{
		return ( av->RecoveryFailed ? USB2_AV_RECOVERY_FAILED : USB2_AV_IO_ERROR );
	}

	event = (PTR) IExec->GetHead( &av->Events );

	if ( ! event )
	{
		request->Event->Dropped = av->EventsDropped;
		av->EventsDropped = 0;

		return ( USB2_AV_NO_EVENT );
	}

	*request->Event = event->Info;
	request->Event->Dropped = av->EventsDropped;
	request->Actual = event->Size;

	if ( event->Size > request->Capacity )
	{
		return ( USB2_AV_SHORT_BUFFER );
	}

	if ( event->Size )
	{
		IExec->CopyMem( event->Data, request->Output, event->Size );
	}

	Remove( av, event );

	av->EventsDropped = 0;

	return ( USB2_AV_OK );
}

// --

S32
AV_GetEvent( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	struct USB2_AVEvent *event, U8 *output, U32 capacity, U32 *actual )
{
	static const struct AVRequest empty;

	struct AVRequest request;

	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( ! event ) || ( ( capacity ) && ( ! output ) ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Operation = AV_GET_EVENT;
	request.Event = event;
	request.Output = output;
	request.Capacity = capacity;

	result = AV_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
