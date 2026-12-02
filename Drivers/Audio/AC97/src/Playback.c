
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIAudio.h"
#include <exec/execbase.h>

// --

struct AC97Position
{
	U32 Complete;
	U16 Status;
	U16 Remaining;
};

// --

// Compare CIV before and after the status and sample-count reads.
static BOOL
ReadPosition( struct PCIAudioBase *base, struct AC97Position *position )
{
	struct PCIDevice *device;

	U32 attempt;
	U8 index;
	U8 current;

	device = base->Device;

	for( attempt = 0; attempt < 4; attempt++ )
	{
		index = device->InByte( base->Hardware.Native + AC97_PO_CIV );

		position->Status = device->InWord( base->Hardware.Native + AC97_PO_SR );

		position->Remaining = device->InWord( base->Hardware.Native + AC97_PO_PICB );

		current = device->InByte( base->Hardware.Native + AC97_PO_CIV );

		if ( index == current )
		{
			if ( ( index > AC97_DESCRIPTOR_MASK ) || ( position->Status == 0xffff ) )
			{
				return ( FALSE );
			}

			position->Complete = ( index - base->Head ) & AC97_DESCRIPTOR_MASK;

			// CELV is a hardware state. LVBCI can be lost when an old event is acknowledged.
			if ( ( ( position->Status & ( AC97_HALTED | AC97_CURRENT_EQUALS_LAST ) ) ==
				( AC97_HALTED | AC97_CURRENT_EQUALS_LAST ) ) && ( position->Complete == base->Count - 1 ) )
			{
				position->Complete++;
			}

			return ( position->Complete <= base->Count );
		}
	}

	return ( FALSE );
}

// --

void
PCIAudio_Stop( struct PCIAudioBase *base, S8 error )
{
	struct AC97Position position;
	struct PCIAudioWrite *write;
	struct PCIDevice *device;

	U32 attempt;
	U32 completed;
	U32 partial;
	U32 remaining;
	U32 length;
	U16 command;
	U16 status;

	device = base->Device;
	completed = 0;
	partial = 0;

	device->OutByte( base->Hardware.Native + AC97_PO_CR, 0 );

	for( attempt = 0; attempt < 2048; attempt++ )
	{
		status = device->InWord( base->Hardware.Native + AC97_PO_SR );

		if ( ( status != 0xffff ) && ( status & AC97_HALTED ) )
		{
			break;
		}
	}

	if ( attempt < 2048 )
	{
		if ( ( base->Count ) && ( ReadPosition( base, &position ) ) )
		{
			completed = position.Complete;

			if ( completed < base->Count )
			{
				write = &base->Writes[( base->Head + completed ) % PCI_AUDIO_BUFFER_SLOTS];
				remaining = position.Remaining * 2;

				if ( ( remaining ) && ( remaining < write->Length ) )
				{
					partial = ( write->Length - remaining ) & ~( PCI_AUDIO_FRAME_BYTES - 1 );
				}
			}
		}

		device->OutByte( base->Hardware.Native + AC97_PO_CR, AC97_RESET );

		for( attempt = 0; attempt < 2048; attempt++ )
		{
			if ( ! ( device->InByte( base->Hardware.Native + AC97_PO_CR ) & AC97_RESET ) )
			{
				break;
			}
		}

		device->OutWord( base->Hardware.Native + AC97_PO_SR, AC97_STATUS_CLEAR );
	}

	if ( attempt == 2048 )
	{
		command = device->ReadConfigWord( PCI_COMMAND );

		device->WriteConfigWord( PCI_COMMAND, command & ~PCI_COMMAND_MASTER );

		base->Fault = TRUE;

		base->Exec->DebugPrintF( "USB2 Audio: AC97 DMA did not stop, disabling bus mastering\n" );
	}

	while( base->Count )
	{
		if ( completed )
		{
			length = base->Writes[base->Head % PCI_AUDIO_BUFFER_SLOTS].Length;
			completed--;
		}
		else
		{
			length = partial;
			partial = 0;
		}

		PCIAudio_Retire( base, length, error );
	}

	if ( base->Ordinary )
	{
		PCIAudio_FinishOrdinary( base, error );
	}

	base->Started = FALSE;
	base->Head = 0;
}

// --

void
PCIAudio_Submit( struct PCIAudioBase *base, struct IOStdReq *request, U32 sent, U32 length )
{
	struct AC97Descriptor *descriptor;
	struct PCIDevice *device;
	struct PCIAudioWrite *write;

	U32 index;
	U32 slot;
	U32 offset;
	U8 *buffer;

	device = base->Device;
	index = ( base->Head + base->Count ) & AC97_DESCRIPTOR_MASK;
	slot = index % PCI_AUDIO_BUFFER_SLOTS;
	offset = ( slot + 1 ) * PCI_AUDIO_BLOCK_BYTES;
	buffer = (U8 *) base->DMA + offset;
	descriptor = &((struct AC97Descriptor *) base->DMA)[index];
	write = &base->Writes[slot];

	base->Exec->CopyMem( (U8 *) request->io_Data + sent, buffer, length );

	descriptor->Address = __builtin_bswap32( base->DMAAddress + offset );
	descriptor->Control = __builtin_bswap32( AC97_INTERRUPT_ON_COMPLETION | ( length / 2 ) );

	base->Exec->CacheClearE( buffer, length, CACRF_ClearD );

	base->Exec->CacheClearE( descriptor, sizeof( *descriptor ), CACRF_ClearD );

	// The controller may fetch the descriptor as soon as LVI is written.
	__asm__ volatile( "sync" : : : "memory" );

	write->Request = request;
	write->Length = length;

	if ( ! base->Count )
	{
		base->Progress = PCIAudio_Now( base );
	}

	if ( ! base->Started )
	{
		device->OutLong( base->Hardware.Native + AC97_PO_BDBAR, base->DMAAddress );
	}

	device->OutByte( base->Hardware.Native + AC97_PO_LVI, index );

	if ( ! base->Started )
	{
		device->OutByte( base->Hardware.Native + AC97_PO_CR, AC97_RUN );

		base->Started = TRUE;
	}

	base->Count++;
}

// --

void
PCIAudio_Poll( struct PCIAudioBase *base )
{
	struct AC97Position position;

	U32 now;

	now = PCIAudio_Now( base );

	if ( ReadPosition( base, &position ) )
	{
		if ( position.Complete )
		{
			base->Progress = now;
		}

		base->Device->OutWord( base->Hardware.Native + AC97_PO_SR, position.Status & AC97_STATUS_CLEAR );

		while( position.Complete )
		{
			PCIAudio_Retire( base, base->Writes[base->Head % PCI_AUDIO_BUFFER_SLOTS].Length, 0 );

			position.Complete--;
		}

		// Exhaustion of the last submitted buffer can also set FIFOE.
		if ( ( base->Count ) && ( position.Status & AC97_FIFO_ERROR ) && ( ! ( position.Status & AC97_LAST_COMPLETE ) ) )
		{
			PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

			return;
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
	}

	if ( ( base->Count ) && ( PCIAudio_Now( base ) - base->Progress >= PCI_AUDIO_TIMEOUT_US ) )
	{
		PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );
	}
}

// --
