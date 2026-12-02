
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "VirtioSound.h"

// --

_Static_assert( sizeof( struct VirtioDMA ) <= PCI_AUDIO_DMA_BYTES, "VirtIO DMA allocation" );
_Static_assert( ( PCI_AUDIO_BUFFER_SLOTS & PCI_AUDIO_INDEX_MASK ) == 0, "VirtIO PCM slot count" );
_Static_assert( VIRTIO_RING_ENTRIES >= 3 * PCI_AUDIO_BUFFER_SLOTS, "VirtIO TX descriptor count" );

static U32
DMAAddress( struct PCIAudioBase *base, const void *buffer )
{
	return ( base->DMAAddress + (U32) ( (const U8 *) buffer - (const U8 *) base->DMA ) );
}

// --

static void
WriteAddress( struct PCIAudioBase *base, U32 offset, const void *buffer )
{
	Virtio_Write( base, &base->Hardware.Common, offset, 4, DMAAddress( base, buffer ) );

	Virtio_Write( base, &base->Hardware.Common, offset + 4, 4, 0 );
}

// --

BOOL
Virtio_InitQueue( struct PCIAudioBase *base, U16 index, U16 size )
{
	struct PCIAudioHardware *hardware;
	struct VirtioQueue *queue;
	struct VirtioRing *ring;

	U32 notify;

	hardware = &base->Hardware;
	queue = &hardware->Queues[index];
	ring = &((struct VirtioDMA *) base->DMA)->Rings[index];

	Virtio_Write( base, &hardware->Common, VIRTIO_QUEUE_SELECT, 2, index );

	if ( ( Virtio_Read( base, &hardware->Common, VIRTIO_QUEUE_ENABLE, 2 ) ) ||
		( Virtio_Read( base, &hardware->Common, VIRTIO_QUEUE_SIZE, 2 ) < size ) )
	{
		return ( FALSE );
	}

	notify = Virtio_Read( base, &hardware->Common, VIRTIO_QUEUE_NOTIFY_OFF, 2 );

	if ( ( hardware->NotifyMultiplier ) &&
		( notify > ( hardware->Notify.Length - 2 ) / hardware->NotifyMultiplier ) )
	{
		return ( FALSE );
	}

	queue->NotifyOffset = notify * hardware->NotifyMultiplier;
	queue->Size = size;

	if ( queue->NotifyOffset & 1 )
	{
		return ( FALSE );
	}

	ring->Avail.Flags = Virtio_LE16( VIRTIO_AVAIL_NO_INTERRUPT );

	base->Exec->CacheClearE( ring, sizeof( *ring ), CACRF_ClearD );

	__asm__ volatile( "sync" : : : "memory" );

	Virtio_Write( base, &hardware->Common, VIRTIO_QUEUE_SIZE, 2, size );

	WriteAddress( base, VIRTIO_QUEUE_DESC, ring->Desc );

	WriteAddress( base, VIRTIO_QUEUE_AVAIL, &ring->Avail );

	WriteAddress( base, VIRTIO_QUEUE_USED, &ring->Used );

	Virtio_Write( base, &hardware->Common, VIRTIO_QUEUE_ENABLE, 2, 1 );

	return ( Virtio_Read( base, &hardware->Common, VIRTIO_QUEUE_ENABLE, 2 ) == 1 );
}

// --

void
Virtio_Desc( struct PCIAudioBase *base, U16 queue, U16 slot, const void *buffer, U32 length, U16 flags, U16 next )
{
	struct VirtioDescriptor *desc;

	desc = &((struct VirtioDMA *) base->DMA)->Rings[queue].Desc[slot];

	desc->Address = Virtio_LE32( DMAAddress( base, buffer ) );
	desc->AddressHigh = 0;
	desc->Length = Virtio_LE32( length );
	desc->Flags = Virtio_LE16( flags );
	desc->Next = Virtio_LE16( next );

	base->Exec->CacheClearE( desc, sizeof( *desc ), CACRF_ClearD );
}

// --

void
Virtio_Offer( struct PCIAudioBase *base, U16 index, U16 slot )
{
	struct VirtioRing *ring;
	struct VirtioQueue *queue;

	volatile U16 *flags;

	ring = &((struct VirtioDMA *) base->DMA)->Rings[index];
	queue = &base->Hardware.Queues[index];
	flags = &ring->Used.Flags;

	ring->Avail.Entries[queue->Available & ( queue->Size - 1 )] = Virtio_LE16( slot );

	base->Exec->CacheClearE( &ring->Avail, sizeof( ring->Avail ), CACRF_ClearD );

	__asm__ volatile( "sync" : : : "memory" );

	queue->Available++;
	ring->Avail.Index = Virtio_LE16( queue->Available );

	base->Exec->CacheClearE( &ring->Avail.Index, sizeof( ring->Avail.Index ), CACRF_ClearD );

	base->Exec->CacheClearE( &ring->Used, sizeof( ring->Used ), CACRF_InvalidateD );

	__asm__ volatile( "sync" : : : "memory" );

	if ( ! ( Virtio_LE16( *flags ) & VIRTIO_USED_NO_NOTIFY ) )
	{
		Virtio_Write( base, &base->Hardware.Notify, queue->NotifyOffset, 2, index );
	}
}

// --

// Return 0 for an empty ring and -1 for an invalid producer index.
S32
Virtio_GetUsed( struct PCIAudioBase *base, U16 index, U32 *id, U32 *length )
{
	struct VirtioRing *ring;
	struct VirtioQueue *queue;
	volatile const struct VirtioUsedEntry *entry;

	volatile const U16 *producer;
	U16 count;

	ring = &((struct VirtioDMA *) base->DMA)->Rings[index];
	queue = &base->Hardware.Queues[index];
	producer = &ring->Used.Index;

	base->Exec->CacheClearE( &ring->Used, sizeof( ring->Used ), CACRF_InvalidateD );

	__asm__ volatile( "sync" : : : "memory" );

	count = (U16) ( Virtio_LE16( *producer ) - queue->Used );

	if ( count > (U16) ( queue->Available - queue->Used ) )
	{
		return ( -1 );
	}

	if ( ! count )
	{
		return ( 0 );
	}

	entry = &ring->Used.Entries[queue->Used & ( queue->Size - 1 )];
	__asm__ volatile( "sync" : : : "memory" );

	*id = Virtio_LE32( entry->Id );
	*length = Virtio_LE32( entry->Length );
	queue->Used++;

	return ( 1 );
}

// --

BOOL
Virtio_Events( struct PCIAudioBase *base )
{
	U32 id;
	U32 length;
	U32 index;
	S32 result;

	for( index = 0; index < 4; index++ )
	{
		result = Virtio_GetUsed( base, VIRTIO_EVENT, &id, &length );

		if ( ! result )
		{
			break;
		}

		if ( ( result < 0 ) || ( id >= 4 ) || ( length != 8 ) )
		{
			return ( FALSE );
		}

		Virtio_Offer( base, VIRTIO_EVENT, id );
	}

	return ( TRUE );
}

// --
