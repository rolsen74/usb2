
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "VirtioSound.h"

// --

static BOOL
Command( struct PCIAudioBase *base, struct DOSIFace *dos, U32 request, U32 response )
{
	struct VirtioDMA *dma;

	U32 started;
	U32 id;
	U32 length;
	U32 tries;
	S32 result;

	dma = base->DMA;
	started = 0;
	tries = 0;
	dma->Response.Status = 0;

	if ( ! dos )
	{
		started = PCIAudio_Now( base );
	}

	base->Exec->CacheClearE( dma->Request, request, CACRF_ClearD );

	base->Exec->CacheClearE( &dma->Response, response, CACRF_ClearD );

	Virtio_Desc( base, VIRTIO_CONTROL, 0, dma->Request, request, VIRTIO_DESC_NEXT, 1 );

	Virtio_Desc( base, VIRTIO_CONTROL, 1, &dma->Response, response, VIRTIO_DESC_WRITE, 0 );

	Virtio_Offer( base, VIRTIO_CONTROL, 0 );

	for( ;; )
	{
		result = Virtio_GetUsed( base, VIRTIO_CONTROL, &id, &length );

		if ( result )
		{
			if ( ( result < 0 ) || ( id ) || ( length != response ) )
			{
				return ( FALSE );
			}

			base->Exec->CacheClearE( &dma->Response, response, CACRF_InvalidateD );

			__asm__ volatile( "sync" : : : "memory" );

			return ( Virtio_LE32( dma->Response.Status ) == VIRTIO_SND_OK );
		}

		if ( dos )
		{
			if ( ++tries > 15 )
			{
				return ( FALSE );
			}

			dos->Delay( 1 );
		}
		else
		{
			if ( PCIAudio_Now( base ) - started >= PCI_AUDIO_TIMEOUT_US )
			{
				return ( FALSE );
			}

			base->Exec->Reschedule();
		}
	}
}

// --

BOOL
Virtio_FindStream( struct PCIAudioBase *base, struct DOSIFace *dos )
{
	struct VirtioDMA *dma;
	struct VirtioPCMInfo *info;
	struct VirtioRegion *common;
	struct VirtioRegion *config;

	U32 attempt;
	U32 count;
	U32 generation;
	U32 index;
	U32 rates;
	U32 wanted;

	dma = base->DMA;
	info = &dma->Response.Info;
	common = &base->Hardware.Common;
	config = &base->Hardware.Config;
	wanted = ( 1U << VIRTIO_PCM_44100 ) | ( 1U << VIRTIO_PCM_48000 );
	count = 0;

	for( attempt = 0; attempt < 8; attempt++ )
	{
		generation = Virtio_Read( base, common, VIRTIO_CONFIG_GENERATION, 1 );

		count = Virtio_Read( base, config, 4, 4 );

		if ( generation == Virtio_Read( base, common, VIRTIO_CONFIG_GENERATION, 1 ) )
		{
			break;
		}
	}

	if ( ( attempt == 8 ) || ( count > 256 ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < count; index++ )
	{
		dma->Request[0] = Virtio_LE32( VIRTIO_PCM_INFO );
		dma->Request[1] = Virtio_LE32( index );
		dma->Request[2] = Virtio_LE32( 1 );
		dma->Request[3] = Virtio_LE32( sizeof( *info ) );

		if ( ! Command( base, dos, 16, sizeof( U32 ) + sizeof( *info ) ) )
		{
			return ( FALSE );
		}

		rates = Virtio_LE32( info->Rates[0] );

		if ( ( ! info->Direction ) && ( info->MinChannels <= 2 ) && ( info->MaxChannels >= 2 ) &&
			( Virtio_LE32( info->Formats[0] ) & ( 1U << VIRTIO_PCM_S16 ) ) && ( ( rates & wanted ) == wanted ) )
		{
			base->Hardware.Stream = index;

			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static BOOL
StreamCommand( struct PCIAudioBase *base, U32 code )
{
	struct VirtioDMA *dma;

	dma = base->DMA;
	dma->Request[0] = Virtio_LE32( code );
	dma->Request[1] = Virtio_LE32( base->Hardware.Stream );

	return ( Command( base, NULL, 8, 4 ) );
}

// --

BOOL
Virtio_PrepareStream( struct PCIAudioBase *base, U32 period )
{
	struct VirtioDMA *dma;

	U32 bufferSize;
	U8 *params;

	dma = base->DMA;
	// Size the device buffer for the largest possible queue, even after a short first write.
	bufferSize = ( PCI_AUDIO_BUFFER_SLOTS * PCI_AUDIO_BLOCK_BYTES + period - 1 ) / period * period;
	dma->Request[0] = Virtio_LE32( VIRTIO_PCM_SET_PARAMS );
	dma->Request[1] = Virtio_LE32( base->Hardware.Stream );
	dma->Request[2] = Virtio_LE32( bufferSize );
	dma->Request[3] = Virtio_LE32( period );
	dma->Request[4] = 0;

	params = (U8 *) &dma->Request[5];
	params[0] = 2;
	params[1] = VIRTIO_PCM_S16;
	params[2] = ( base->Rate == PCI_AUDIO_RATE ) ? VIRTIO_PCM_48000 : VIRTIO_PCM_44100;
	params[3] = 0;

	return ( ( Command( base, NULL, 24, 4 ) ) && ( StreamCommand( base, VIRTIO_PCM_PREPARE ) ) );
}

// --

BOOL
Virtio_StartStream( struct PCIAudioBase *base )
{
	return ( StreamCommand( base, VIRTIO_PCM_START ) );
}

// --

BOOL
Virtio_StopStream( struct PCIAudioBase *base )
{
	return ( ( StreamCommand( base, VIRTIO_PCM_STOP ) ) && ( StreamCommand( base, VIRTIO_PCM_RELEASE ) ) );
}

// --
