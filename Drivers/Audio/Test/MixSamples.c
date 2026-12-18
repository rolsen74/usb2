
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MixTest.h"
#include <devices/usb2pcm.h>

// --

static void
Mix_Accumulate( struct MixStream *stream, const struct MixFilter *filter, S32 *mixed, U32 *peak )
{
	S32 first;
	S32 next;
	S32 scaled;
	S32 values[MIX_CHANNELS];
	U32 following;
	U32 channel;
	U32 fraction;
	U32 advance;

	if ( stream->RampFrames )
	{
		stream->Gain += ( stream->TargetGain - stream->Gain ) / (S32) stream->RampFrames;
		stream->RampFrames--;
	}

	if ( stream->Gain )
	{
		// Use 15 fractional bits for interpolation so the signed product fits S32.
		fraction = stream->Phase >> 1;

		if ( filter )
		{
			Mix_FilterFrame( stream, filter, values );
		}
		else if ( ! fraction )
		{
			values[0] = stream->Queue[stream->Read][0];
			values[1] = stream->Queue[stream->Read][1];
		}
		else
		{
			following = ( stream->Status.Frames > 1 ) ? ( stream->Read + 1 ) % MIX_QUEUE_FRAMES : stream->Read;

			for( channel = 0; channel < MIX_CHANNELS; channel++ )
			{
				first = stream->Queue[stream->Read][channel];
				next = stream->Queue[following][channel];
				values[channel] = first + ( ( next - first ) * (S32) fraction >> 15 );
			}
		}

		for( channel = 0; channel < MIX_CHANNELS; channel++ )
		{
			scaled = values[channel] * stream->Gain / 100;
			mixed[channel] += scaled;
			*peak = MAX( *peak, (U32) ( scaled < 0 ? -scaled : scaled ) );
		}
	}

	// Consume muted frames so queued PCM and resampling stay on the playback clock.
	stream->Phase += stream->Step;
	stream->PhaseRemainder += stream->StepRemainder;

	if ( stream->PhaseRemainder >= stream->TargetRate )
	{
		stream->Phase++;
		stream->PhaseRemainder -= stream->TargetRate;
	}

	advance = MIN( stream->Phase >> MIX_PHASE_BITS, stream->Status.Frames );
	stream->Read = ( stream->Read + advance ) % MIX_QUEUE_FRAMES;
	stream->History = MIN( MIX_FILTER_RADIUS, stream->History + advance );
	stream->Status.Frames -= advance;
	stream->Phase &= MIX_PHASE_MASK;

	if ( ! stream->Status.Frames )
	{
		stream->History = 0;
		stream->Phase = 0;
		stream->PhaseRemainder = 0;
	}
}

// --

void
Mix_RenderFrames( struct MixServer *server, struct MixOutput *output, struct MixWrite *write, U32 route, U32 frames, U32 mask )
{
	struct MixStream *stream;
	struct MixStream *active[MIX_ENGINE_STREAMS];
	const struct MixFilter *filters[MIX_ENGINE_STREAMS];

	U8 *pcm;
	U64 step;
	S32 value;
	S32 mixed[MIX_CHANNELS];
	S32 gain;
	S32 outputGain;
	U32 masterGain;
	U32 masterPeak;
	U32 index;
	U32 activeCount;
	U32 frame;
	U32 channel;
	U32 peak;
	U32 programPeaks[MIX_ENGINE_STREAMS];
	BOOL meterMaster;

	pcm = write->PCM;
	write->Streams = mask;
	activeCount = 0;
	peak = 0;
	masterPeak = 0;
	masterGain = server->MasterMuted ? 0 : server->Master;
	meterMaster = ( mask ) && ( ( ! output->DeviceVolume ) || ( output->Level ) );
	outputGain = ( output->Level & USB2_AHI_PLAYBACK_MUTED ) ? 0 : 100U - output->Level;

	if ( ! output->DeviceVolume )
	{
		outputGain *= masterGain;
	}
	else
	{
		outputGain *= USB2_AHI_PLAYBACK_VOLUME_FULL;
	}

	if ( mask & ( mask - 1U ) )
	{
		output->Status.MixedBatches++;
	}

	for( index = 0; index < MIX_ENGINE_STREAMS; index++ )
	{
		if ( mask & ( 1U << index ) )
		{
			stream = & server->Streams[index];
			filters[activeCount] = Mix_PrepareFilter( stream, route, output->Status.Rate );
			programPeaks[activeCount] = 0;

			active[activeCount++] = stream;
			stream->Status.InFlight++;
			write->SourceFrames[index] = stream->Status.Frames;
			gain = stream->Status.Muted ? 0 : (S32) stream->Status.Gain * MIX_GAIN_SCALE;

			if ( stream->LastOutput != route )
			{
				stream->LastOutput = route;
				stream->History = 0;
				stream->Gain = 0;
				stream->TargetGain = gain;
				stream->RampFrames = output->Status.Rate / MIX_GAIN_RAMP_HZ;
			}
			else if ( stream->TargetGain != gain )
			{
				stream->TargetGain = gain;
				stream->RampFrames = output->Status.Rate / MIX_GAIN_RAMP_HZ;
			}

			if ( stream->TargetRate != output->Status.Rate )
			{
				step = (U64) stream->Status.Rate << MIX_PHASE_BITS;
				stream->TargetRate = output->Status.Rate;
				stream->Step = step / stream->TargetRate;
				stream->StepRemainder = step % stream->TargetRate;
				stream->PhaseRemainder = 0;
			}
		}
	}

	for( frame = 0; frame < frames; frame++ )
	{
		mixed[0] = 0;
		mixed[1] = 0;

		for( index = 0; index < activeCount; index++ )
		{
			stream = active[index];

			if ( stream->Status.Frames )
			{
				Mix_Accumulate( stream, filters[index], mixed, &programPeaks[index] );
			}
		}

		for( channel = 0; channel < MIX_CHANNELS; channel++ )
		{
			if ( meterMaster )
			{
				value = mixed[channel];
				masterPeak = MAX( masterPeak, (U32) ( value < 0 ? -value : value ) );
			}

			// Mixed samples carry eight fractional bits after gain. Scale before clipping.
			value = mixed[channel] / 10000 * outputGain +
				( mixed[channel] % 10000 ) * outputGain / 10000;
			value = MAX( -8388608, MIN( value, 8388607 ) );
			peak = MAX( peak, (U32) ( value < 0 ? -value : value ) );

			AudioPCM_Encode( pcm, output->Encoding, output->SampleBytes, (S32) ( (U32) value << 8 ) );

			pcm += output->SampleBytes;
		}
	}

	write->MasterPeak = meterMaster ? MIN( 32768U, (U64) masterPeak * masterGain / ( USB2_AHI_PLAYBACK_VOLUME_FULL * 256U ) ) : ~0U;
	output->Peak = MAX( ( output->PeakTick == server->Tick ) ? output->Peak : 0, peak >> 8 );
	output->PeakTick = server->Tick;

	for( index = 0; index < activeCount; index++ )
	{
		stream = active[index];
		stream->Peak = MAX( ( stream->PeakTick == server->Tick ) ? stream->Peak : 0, programPeaks[index] >> 8 );
		stream->PeakTick = server->Tick;
	}

	for( index = 0; index < MIX_ENGINE_STREAMS; index++ )
	{
		if ( mask & ( 1U << index ) )
		{
			write->SourceFrames[index] -= server->Streams[index].Status.Frames;
		}
	}

}
