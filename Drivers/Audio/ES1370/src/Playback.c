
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

static BOOL
Halt( struct PCIAudioBase *base )
{
	struct PCIDevice *device;

	U32 attempt;
	U32 control;
	U16 command;

	device = base->Device;

	device->OutLong( base->Hardware.Port + ES_CONTROL, base->Hardware.Control );

	for( attempt = 0; attempt < 2048; attempt++ )
	{
		control = device->InLong( base->Hardware.Port + ES_CONTROL );

		if ( ( control != 0xffffffffU ) && ( ! ( control & ( ES_ADC_ENABLE | ES_DAC2_ENABLE | ES_DAC1_ENABLE ) ) ) )
		{
			return ( TRUE );
		}
	}

	command = device->ReadConfigWord( PCI_COMMAND );

	device->WriteConfigWord( PCI_COMMAND, command & ~PCI_COMMAND_MASTER );

	base->Fault = TRUE;

	base->Exec->DebugPrintF( "USB2 Audio: ES1370 DMA did not stop, disabling bus mastering\n" );

	return ( FALSE );
}

// --

static BOOL
ReadPlayCursor( struct PCIAudioBase *base, U32 *cursor )
{
	U32 samples;

	samples = base->Device->InLong( base->Hardware.Port + ES_DAC2_SAMPLES );

	if ( ( ( samples & 0xffff ) != ( ES_RING_FRAMES - 1 ) ) || ( ( samples >> 16 ) >= ES_RING_FRAMES ) )
	{
		return ( FALSE );
	}

	*cursor = ( ES_RING_FRAMES - 1 - ( samples >> 16 ) ) * PCI_AUDIO_FRAME_BYTES;

	return ( TRUE );
}

// --

static void
Silence( struct PCIAudioBase *base, U32 offset, U32 length )
{
	U32 *samples;

	U32 bytes;
	U32 index;

	while( length )
	{
		bytes = ES_RING_BYTES - offset;

		if ( bytes > length )
		{
			bytes = length;
		}

		samples = (U32 *) ( (U8 *) base->DMA + offset );

		for( index = 0; index < bytes / sizeof( *samples ); index++ )
		{
			samples[index] = 0;
		}

		base->Exec->CacheClearE( samples, bytes, CACRF_ClearD );

		length -= bytes;
		offset = 0;
	}
}

// --

static void
Account( struct PCIAudioBase *base, U32 cursor, S8 error )
{
	struct PCIAudioHardware *hardware;
	struct PCIAudioWrite *write;

	U32 bytes;
	U32 remaining;

	hardware = &base->Hardware;
	bytes = ( cursor - hardware->PlayCursor ) & ES_RING_MASK;

	if ( bytes > hardware->Pending )
	{
		bytes = hardware->Pending;
	}

	Silence( base, hardware->PlayCursor, bytes );

	hardware->PlayCursor = cursor;
	hardware->Pending -= bytes;

	while( bytes )
	{
		write = &base->Writes[base->Head % PCI_AUDIO_BUFFER_SLOTS];
		remaining = write->Length - hardware->HeadBytes;

		if ( bytes < remaining )
		{
			hardware->HeadBytes += bytes;

			break;
		}

		bytes -= remaining;
		hardware->HeadBytes = 0;
		hardware->Published--;

		PCIAudio_Retire( base, write->Length, error );
	}
}

// --

static void
ResetRing( struct PCIAudioBase *base )
{
	base->Hardware.PlayCursor = 0;
	base->Hardware.WriteCursor = 0;
	base->Hardware.Pending = 0;
	base->Hardware.Published = 0;
	base->Hardware.HeadBytes = 0;
	base->Started = FALSE;
}

// --

static void
AccountStopped( struct PCIAudioBase *base, S8 error )
{
	U32 cursor;

	if ( ( ReadPlayCursor( base, &cursor ) ) &&
		( PCIAudio_Now( base ) - base->Hardware.LastPoll < PCI_AUDIO_TIMEOUT_US ) )
	{
		Account( base, cursor, error );
	}
}

// --

static void
RetireWrites( struct PCIAudioBase *base, U32 count, S8 error )
{
	while( count )
	{
		PCIAudio_Retire( base, base->Hardware.HeadBytes, error );

		base->Hardware.HeadBytes = 0;
		count--;
	}
}

// --

void
PCIAudio_Stop( struct PCIAudioBase *base, S8 error )
{
	if ( ( ! base->Fault ) && ( Halt( base ) ) && ( base->Started ) )
	{
		AccountStopped( base, error );
	}

	RetireWrites( base, base->Count, error );

	if ( base->Ordinary )
	{
		PCIAudio_FinishOrdinary( base, error );
	}

	ResetRing( base );
}

// --

static void
RecoverCopy( struct PCIAudioBase *base )
{
	if ( ( base->Ordinary ) || ( ! Halt( base ) ) )
	{
		PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

		return;
	}

	// Published data precedes the uncertain copy and occupies a different part of the ring.
	AccountStopped( base, 0 );

	// Fail the unfinished published writes and the write involved in the copy.
	// Later queued writes still have their original PCM and can use a fresh ring.
	RetireWrites( base, base->Hardware.Published + 1, AUDIO_ERR_SHORT_WRITE );

	ResetRing( base );
}

// --

static void
StartRing( struct PCIAudioBase *base )
{
	struct PCIAudioHardware *hardware;
	struct PCIDevice *device;

	U32 divisor;

	hardware = &base->Hardware;
	device = base->Device;
	divisor = ES_CLOCK_SOURCE / base->Rate - 2;
	hardware->Control = ES_CODEC_ENABLE | ( divisor << ES_CLOCK_SHIFT );

	device->OutLong( hardware->Port + ES_PAGE, ES_PAGE_DAC );

	device->OutLong( hardware->Port + ES_DAC2_ADDRESS, base->DMAAddress );

	device->OutLong( hardware->Port + ES_DAC2_FRAME, ES_RING_FRAMES - 1 );

	device->OutLong( hardware->Port + ES_DAC2_SAMPLES, ES_RING_FRAMES - 1 );

	device->OutLong( hardware->Port + ES_SERIAL, ES_DAC2_STEREO16 | ES_DAC2_END_INCREMENT );

	base->Progress = PCIAudio_Now( base );
	hardware->LastPoll = base->Progress;

	device->OutLong( hardware->Port + ES_CONTROL, hardware->Control | ES_DAC2_ENABLE );

	base->Started = TRUE;
}

// --

void
PCIAudio_Submit( struct PCIAudioBase *base, struct IOStdReq *request, U32 sent, U32 length )
{
	struct PCIAudioWrite *write;

	write = &base->Writes[( base->Head + base->Count ) % PCI_AUDIO_BUFFER_SLOTS];
	write->Request = request;
	write->Offset = sent;
	write->Length = length;
	base->Count++;
}

// --

static void
CopyPCM( struct PCIAudioBase *base, const struct PCIAudioWrite *write )
{
	const U8 *source;
	U8 *buffer;
	U32 bytes;
	U32 offset;
	U32 remaining;

	source = (const U8 *) write->Request->io_Data + write->Offset;
	offset = base->Hardware.WriteCursor;
	remaining = write->Length;

	while( remaining )
	{
		bytes = ES_RING_BYTES - offset;

		if ( bytes > remaining )
		{
			bytes = remaining;
		}

		buffer = (U8 *) base->DMA + offset;

		base->Exec->CopyMem( source, buffer, bytes );

		base->Exec->CacheClearE( buffer, bytes, CACRF_ClearD );

		source += bytes;
		remaining -= bytes;
		offset = 0;
	}

	__asm__ volatile( "sync" : : : "memory" );
}

// --

static BOOL
ReadFetchLead( struct PCIAudioBase *base, U32 *lead )
{
	U32 frame;
	U32 cursor;

	frame = base->Device->InLong( base->Hardware.Port + ES_DAC2_FRAME );

	if ( ( ( frame & 0xffff ) != ( ES_RING_FRAMES - 1 ) ) || ( ( frame >> 16 ) >= ES_RING_FRAMES ) ||
		( PCIAudio_Now( base ) - base->Hardware.LastPoll >= PCI_AUDIO_TIMEOUT_US ) )
	{
		return ( FALSE );
	}

	cursor = ( frame >> 16 ) * PCI_AUDIO_FRAME_BYTES;
	*lead = ( cursor - base->Hardware.PlayCursor ) & ES_RING_MASK;

	return ( TRUE );
}

// --

static void
PublishWrites( struct PCIAudioBase *base )
{
	struct PCIAudioHardware *hardware;
	struct PCIAudioWrite *write;

	U32 lead;

	hardware = &base->Hardware;

	if ( hardware->Published == base->Count )
	{
		return;
	}

	if ( ! base->Started )
	{
		Silence( base, 0, ES_RING_BYTES );
	}

	while( hardware->Published < base->Count )
	{
		if ( base->Started )
		{
			if ( ! ReadFetchLead( base, &lead ) )
			{
				PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

				return;
			}

			// Leave room for an in-flight PCI burst. Let a short tail drain first.
			if ( lead + ES_DMA_BURST_BYTES > hardware->Pending )
			{
				return;
			}
		}

		write = &base->Writes[( base->Head + hardware->Published ) % PCI_AUDIO_BUFFER_SLOTS];

		CopyPCM( base, write );

		// If DMA reached the new write during the copy, its contents are uncertain.
		if ( ( base->Started ) && ( ( ! ReadFetchLead( base, &lead ) ) ||
			( lead + ES_DMA_BURST_BYTES > hardware->Pending ) ) )
		{
			RecoverCopy( base );

			return;
		}

		hardware->WriteCursor = ( hardware->WriteCursor + write->Length ) & ES_RING_MASK;
		hardware->Pending += write->Length;
		hardware->Published++;
	}

	if ( ! base->Started )
	{
		StartRing( base );
	}
}

// --

void
PCIAudio_Poll( struct PCIAudioBase *base )
{
	struct PCIAudioHardware *hardware;

	U32 cursor;
	U32 now;

	hardware = &base->Hardware;

	if ( base->Started )
	{
		now = PCIAudio_Now( base );

		if ( ( now - hardware->LastPoll >= PCI_AUDIO_TIMEOUT_US ) || ( ! ReadPlayCursor( base, &cursor ) ) ||
			( PCIAudio_Now( base ) - hardware->LastPoll >= PCI_AUDIO_TIMEOUT_US ) )
		{
			PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

			return;
		}

		hardware->LastPoll = now;

		if ( cursor != hardware->PlayCursor )
		{
			base->Progress = now;

			Account( base, cursor, 0 );
		}

		if ( ! hardware->Published )
		{
			if ( ! Halt( base ) )
			{
				PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

				return;
			}

			ResetRing( base );
		}
		else if ( now - base->Progress >= PCI_AUDIO_TIMEOUT_US )
		{
			PCIAudio_Stop( base, AUDIO_ERR_SHORT_WRITE );

			return;
		}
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

	PublishWrites( base );
}

// --
