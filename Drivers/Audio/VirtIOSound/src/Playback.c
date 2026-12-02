
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "VirtioSound.h"

// --

void
PCIAudio_Submit( struct PCIAudioBase *base, struct IOStdReq *request, U32 offset, U32 length )
{
	struct PCIAudioWrite *write;

	write = &base->Writes[( base->Head + base->Count ) & PCI_AUDIO_INDEX_MASK];
	write->Request = request;
	write->Offset = offset;
	write->Length = length;
	base->Count++;
}

// --

static void
WritePCM( struct PCIAudioBase *base, const struct PCIAudioWrite *write, struct VirtioPacket *packet )
{
	const U8 *source;
	U32 byte;

	source = (const U8 *) write->Request->io_Data + write->Offset;

	if ( base->Hardware.BigEndianPCM )
	{
		for( byte = 0; byte < write->Length; byte += 2 )
		{
			packet->PCM[byte] = source[byte + 1];
			packet->PCM[byte + 1] = source[byte];
		}
	}
	else
	{
		base->Exec->CopyMem( source, packet->PCM, write->Length );
	}
}

// --

static void
PublishWrites( struct PCIAudioBase *base )
{
	struct PCIAudioHardware *hardware;
	struct PCIAudioWrite *write;
	struct VirtioDMA *dma;
	struct VirtioPacket *packet;

	U32 slot;
	U16 desc;

	hardware = &base->Hardware;
	dma = base->DMA;

	while( hardware->Published < base->Count )
	{
		slot = ( base->Head + hardware->Published ) & PCI_AUDIO_INDEX_MASK;
		desc = slot * 3;
		write = &base->Writes[slot];
		packet = &dma->Packets[slot];
		packet->Stream = Virtio_LE32( hardware->Stream );
		packet->Status[0] = 0;
		hardware->Writes[slot].Active = TRUE;
		hardware->Writes[slot].Done = FALSE;

		WritePCM( base, write, packet );

		base->Exec->CacheClearE( packet, sizeof( *packet ), CACRF_ClearD );

		Virtio_Desc( base, VIRTIO_TX, desc, &packet->Stream, sizeof( packet->Stream ), VIRTIO_DESC_NEXT, desc + 1 );

		Virtio_Desc( base, VIRTIO_TX, desc + 1, packet->PCM, write->Length, VIRTIO_DESC_NEXT, desc + 2 );

		Virtio_Desc( base, VIRTIO_TX, desc + 2, packet->Status, sizeof( packet->Status ), VIRTIO_DESC_WRITE, 0 );

		hardware->Published++;

		Virtio_Offer( base, VIRTIO_TX, desc );
	}
}

// --

static BOOL
Collect( struct PCIAudioBase *base )
{
	struct PCIAudioHardware *hardware;
	struct VirtioWrite *write;
	struct VirtioDMA *dma;
	struct VirtioPacket *packet;

	U32 id;
	U32 length;
	U32 slot;
	S32 result;

	hardware = &base->Hardware;
	dma = base->DMA;

	while( ( result = Virtio_GetUsed( base, VIRTIO_TX, &id, &length ) ) )
	{
		if ( ( result < 0 ) || ( id >= 3 * PCI_AUDIO_BUFFER_SLOTS ) || ( id % 3 ) ||
			( length != sizeof( packet->Status ) ) )
		{
			return ( FALSE );
		}

		slot = id / 3;
		write = &hardware->Writes[slot];
		packet = &dma->Packets[slot];

		if ( ( ! write->Active ) || ( write->Done ) )
		{
			return ( FALSE );
		}

		base->Exec->CacheClearE( packet->Status, sizeof( packet->Status ), CACRF_InvalidateD );

		__asm__ volatile( "sync" : : : "memory" );

		write->Done = TRUE;
		write->Success = Virtio_LE32( packet->Status[0] ) == VIRTIO_SND_OK;
	}

	return ( TRUE );
}

// --

static void
FinishWrites( struct PCIAudioBase *base, S8 error )
{
	struct VirtioWrite *done;

	U32 bytes;
	S8 result;

	while( base->Count )
	{
		done = &base->Hardware.Writes[base->Head];
		bytes = 0;
		result = error;

		if ( ( done->Active ) && ( done->Done ) && ( done->Success ) )
		{
			bytes = base->Writes[base->Head].Length;
			result = 0;
		}

		done->Active = FALSE;

		PCIAudio_Retire( base, bytes, result );
	}

	base->Hardware.Published = 0;
	base->Started = FALSE;

	if ( base->Ordinary )
	{
		result = base->Ordinary->io_Actual == base->Ordinary->io_Length ? 0 : error;

		PCIAudio_FinishOrdinary( base, result );
	}
}

// --

static void
Fail( struct PCIAudioBase *base )
{
	base->Exec->DebugPrintF( "USB2 Audio: VirtIO Sound stream failed\n" );

	base->Fault = TRUE;

	PCIAudio_Quiesce( base );

	FinishWrites( base, AUDIO_ERR_SHORT_WRITE );
}

// --

void
PCIAudio_Stop( struct PCIAudioBase *base, S8 error )
{
	struct VirtioQueue *queue;

	U32 id;
	U32 length;
	S32 result;

	queue = &base->Hardware.Queues[VIRTIO_TX];

	if ( base->Started )
	{
		// RELEASE can return discarded buffers with a success status.
		if ( ( ! Collect( base ) ) || ( ! Virtio_StopStream( base ) ) )
		{
			Fail( base );

			return;
		}

		do
		{
			result = Virtio_GetUsed( base, VIRTIO_TX, &id, &length );
		}
		while( result > 0 );

		if ( ( result < 0 ) || ( queue->Available != queue->Used ) )
		{
			Fail( base );

			return;
		}
	}

	FinishWrites( base, error );
}

// --

void
PCIAudio_Poll( struct PCIAudioBase *base )
{
	struct PCIAudioHardware *hardware;
	struct VirtioWrite *done;

	U32 status;

	hardware = &base->Hardware;

	status = Virtio_Read( base, &hardware->Common, VIRTIO_DEVICE_STATUS, 1 );

	if ( ( status & ( VIRTIO_STATUS_NEEDS_RESET | VIRTIO_STATUS_FAILED ) ) || ( ! ( status & VIRTIO_STATUS_DRIVER_OK ) ) )
	{
		Fail( base );

		return;
	}

	if ( ! base->Started )
	{
		if ( ! Virtio_PrepareStream( base, base->Writes[base->Head].Length ) )
		{
			Fail( base );

			return;
		}

		PublishWrites( base );

		if ( ! Virtio_StartStream( base ) )
		{
			Fail( base );

			return;
		}

		base->Started = TRUE;

		base->Progress = PCIAudio_Now( base );
	}

	if ( ( ! Virtio_Events( base ) ) || ( ! Collect( base ) ) )
	{
		Fail( base );

		return;
	}

	while( hardware->Published )
	{
		done = &hardware->Writes[base->Head];

		if ( ! done->Done )
		{
			break;
		}

		if ( ! done->Success )
		{
			PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

			return;
		}

		done->Active = FALSE;
		hardware->Published--;

		PCIAudio_Retire( base, base->Writes[base->Head].Length, 0 );

		base->Progress = PCIAudio_Now( base );
	}

	if ( base->Ordinary )
	{
		if ( base->Ordinary->io_Actual == base->Ordinary->io_Length )
		{
			PCIAudio_FinishOrdinary( base, 0 );
		}
		else
		{
			PCIAudio_FillOrdinary( base );
		}
	}

	if ( ! hardware->Published )
	{
		base->Progress = PCIAudio_Now( base );
	}
	else if ( PCIAudio_Now( base ) - base->Progress >= PCI_AUDIO_TIMEOUT_US )
	{
		PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

		return;
	}

	PublishWrites( base );
}

// --
