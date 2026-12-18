
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <devices/usb2pcm.h>

// --

SEC_CODE void
Audio_Write_Start( struct AudioUnit *unit )
{
	struct USB2_IORequest *ioreq;
	struct AudioWriteBatch *batch;
	struct AudioWrite *write;

	U8 *payload;
	U8 *dest;
	U64 samples;
	U32 framesize;
	U32 queued;
	U32 slot;
	U32 packet;
	U32 bytes;
	U32 offset;
	U32 index;
	U32 request;
	U32 nominal;
	U32 available;
	U32 capacity;
	U32 length;
	U32 byte;
	U32 header;
	U32 sampleBytes;
	U32 volume;
	U32 control;
	U32 deviceLevel;
	U32 gain;
	U32 peak;
	U8 silence;
	S32 opaque;
	S32 feedback;

	if ( ( unit->Detached ) || ( unit->ClockFault ) || ( ! unit->WriteCount ) )
	{
		return;
	}

	framesize = Audio_StreamFrameBytes( &unit->Format );
	sampleBytes = AudioPCM_SampleBytes( unit->Format.Encoding );
	capacity = unit->PacketBytes;
	queued = 0;
	feedback = unit->Feedback || unit->ImplicitAddress;
	opaque = unit->Format.Encoding == AUDIO_ENCODING_DSD_LE64 || unit->Format.Encoding == AUDIO_ENCODING_IEC61937_LE16;
	header = unit->ControlBytes ? 4 : 0;
	silence = 0;

	switch( unit->Format.Encoding )
	{
		case AUDIO_ENCODING_PCM_U8: silence = 0x80; break;
		case AUDIO_ENCODING_ALAW: silence = 0xd5; break;
		case AUDIO_ENCODING_MULAW: silence = 0xff; break;
	}

	for( request = 0; request < unit->WriteCount; request++ )
	{
		write = &unit->Writes[( unit->WriteHead + request ) % AUDIO_WRITE_REQUESTS];

		if ( write->Request->io_Flags & AUDIO_IO_ABORT )
		{
			return;
		}

		available = write->Request->io_Length - write->Queued;
		queued += MIN( available, ~0U - queued );
	}

	if ( ( unit->ImplicitAddress ) && ( ! Audio_ImplicitRate( unit ) ) )
	{
		Audio_Write_Stop( unit, AUDIO_ERR_FEEDBACK );

		return;
	}

	Audio_Feedback_Start( unit );

	while( queued )
	{
		slot = unit->WriteSlot;
		batch = &unit->WriteBatches[slot];

		if ( batch->Owners )
		{
			return;
		}

		if ( ( ( unit->Feedback ) || ( unit->ImplicitAddress ) ) && ( unit->FeedbackAge >= AUDIO_FEEDBACK_TIMEOUT ) )
		{
			Audio_Write_Stop( unit, AUDIO_ERR_FEEDBACK );

			return;
		}

		ioreq = unit->Stream->IORequests[slot];
		volume = USB2_AHI_PLAYBACK_VOLUME_FULL;
		deviceLevel = AUDIO_ENDPOINT_LEVEL_FULL;

		if ( sampleBytes )
		{
			if ( ( USB2_Attr_Get( 0, USB2Tag_Attr_AHIUnitControl, &control, sizeof( control ) ) == sizeof( control ) ) &&
				( ( control & ~USB2_AHI_PLAYBACK_MUTED ) <= USB2_AHI_PLAYBACK_VOLUME_FULL ) )
			{
				volume = ( control & USB2_AHI_PLAYBACK_MUTED ) ? 0 : control;
			}
			else
			{
				// Wait for a valid master level rather than sending an unscaled batch.
				volume = 0;
			}

			if ( volume != unit->LastPlaybackVolume )
			{
#ifndef USB2_QUIET
				DebugPrintF( "USB Audio: output unit %lu, master volume %lu%%.\n", unit->UnitNr, volume );
#endif

				unit->LastPlaybackVolume = volume;
			}

			deviceLevel = __atomic_load_n( &unit->EndpointLevel, __ATOMIC_RELAXED );
			deviceLevel = ( deviceLevel & AUDIO_ENDPOINT_LEVEL_MUTED ) ? 0 : deviceLevel;
		}

		gain = volume * deviceLevel;
		batch->DeviceAttenuated = deviceLevel < AUDIO_ENDPOINT_LEVEL_FULL;

		for( packet = 0; ( packet < unit->PacketCount ) && ( queued ); packet++ )
		{
			samples = (U64) unit->Format.SampleRate * unit->IntervalUS + unit->WritePhase;
			nominal = samples / 1000000U;
			unit->WritePhase = samples % 1000000U;
			dest = (U8 *) unit->Stream->Buffers[slot] + packet * capacity;

			if ( header )
			{
				dest[0] = 2;
				dest[1] = 0;
				dest[2] = 0;
				dest[3] = 0;
				dest += header;
			}

			payload = unit->WriteScratch ? unit->WriteScratch : dest;

			if ( ( feedback ) && ( ! unit->WriteScratch ) )
			{
				nominal = Audio_FeedbackFrames( unit, nominal );
			}

			length = nominal * framesize;
			offset = 0;
			batch->MasterPeak[packet] = 0;

			for( request = 0; request < AUDIO_WRITE_REQUESTS; request++ )
			{
				batch->Source[packet][request] = 0;
			}

			if ( ( unit->LockIntervals ) && ( ! opaque ) )
			{
				unit->LockIntervals--;

				for( byte = 0; byte < length; byte++ )
				{
					dest[byte] = silence;
				}

				batch->Owners |= AUDIO_WRITE_WARMUP;
				batch->Wire[packet] = length + header;
				batch->Payload[packet] = 0;
				batch->Lengths[packet] = length + header;

				continue;
			}

			length = MIN( length, queued );

			for( request = 0; ( request < unit->WriteCount ) && ( offset < length ); request++ )
			{
				index = ( unit->WriteHead + request ) % AUDIO_WRITE_REQUESTS;
				write = &unit->Writes[index];
				bytes = MIN( length - offset, write->Request->io_Length - write->Queued );

				if ( bytes )
				{
					CopyMem( (U8 *) write->Request->io_Data + write->Queued,
						payload + offset, bytes );

					batch->Source[packet][index] = bytes;
					batch->Owners |= 1U << index;
					write->Queued += bytes;
					offset += bytes;
				}
			}

			if ( unit->WriteScratch )
			{
				length = Audio_Feedback_Packet( unit, payload, dest, length / framesize, nominal );
			}

			if ( ( batch->DeviceAttenuated ) && ( volume ) && ( offset ) && ( length >= framesize ) )
			{
				peak = AudioPCM_Peak( &unit->Format, dest, length );
				batch->MasterPeak[packet] = peak * volume / USB2_AHI_PLAYBACK_VOLUME_FULL;
			}

			if ( ( sampleBytes ) && ( gain < USB2_AHI_PLAYBACK_VOLUME_FULL * AUDIO_ENDPOINT_LEVEL_FULL ) )
			{
				Audio_ScalePCM( dest, length, unit->Format.Encoding, sampleBytes, gain );
			}

			if ( feedback )
			{
				unit->FeedbackAge += unit->IntervalUS;
			}

			batch->Payload[packet] = length;

			// Clocked sinks can require a complete service interval, including the final write.
			if ( ( ! feedback ) && ( ! opaque ) )
			{
				for( byte = length; byte < nominal * framesize; byte++ )
				{
					dest[byte] = silence;
				}

				length = nominal * framesize;
			}

			batch->Wire[packet] = length + header;
			batch->Lengths[packet] = length + header;
			queued -= offset;
		}

		ioreq->io_Command = CMD_WRITE;
		ioreq->io_Actual = 0;
		ioreq->io_Offset = 0;
		ioreq->io_Data = unit->Stream->Buffers[slot];
		ioreq->io_AllowShortPackets = FALSE;
		ioreq->io_IsoPacketLengths = batch->Lengths;
		ioreq->io_TimeOut = AUDIO_READ_TIMEOUT;
		ioreq->io_UserValue = slot;
		ioreq->io_Length = packet * capacity;
		ioreq->io_IsoPacketCount = packet;
		unit->WriteSlot = ( slot + 1 ) % AUDIO_USB_REQUESTS;

		SendIO( (PTR) ioreq );
	}
}

// --
