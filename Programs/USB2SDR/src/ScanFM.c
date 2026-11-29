
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "SDRWindow.h"
#include "../../../Drivers/SDR/src/FM.h"

// --

#define CHANNELS_PER_SLICE 8U
#define ANALYZED_BLOCKS 3U
#define SLICE_BYTES ( ( 1U + ANALYZED_BLOCKS ) * 65536U )

struct ScanSlice
{
	struct SDRSpectrumAnalyzer *Analyzer;

	U32 Blocks;
	U8 Levels[SPECTRUM_BINS];
};

// --

static S32
MeasureSlice( PTR context, const U8 *samples, U32 bytes )
{
	struct ScanSlice *slice;

	U8 levels[SPECTRUM_BINS];
	U32 bin;

	slice = context;

	// Let the tuner settle before measuring the spectrum.
	if ( slice->Blocks++ )
	{
		SDR_AnalyzeSpectrum( slice->Analyzer, samples, bytes, levels );

		for( bin = 0; bin < SPECTRUM_BINS; bin++ )
		{
			slice->Levels[bin] += levels[bin];
		}
	}

	return ( TRUE );
}

// --

S32
SDR_ScanFM( struct SDRCaptureJob *job, struct USB2_Register *reg, U8 endpoint )
{
	struct ScanSlice slice;
	struct SDRTuning tuning;
	struct SDRIQStatus status;

	U32 first;
	U32 sliceFirst;
	U32 remaining;
	U32 channels;
	U32 last;
	U32 station;
	U32 best;
	U32 bestScore;
	U32 score;
	U32 bin;
	S32 result;
	BOOL cancelled;
	BOOL seek;

	tuning = job->Tuning;
	best = 0;
	bestScore = 0;
	seek = ( job->Mode == SDR_MODE_SEEK );
	remaining = ( SDR_FM_MAX_HZ - SDR_FM_MIN_HZ ) / SDR_FM_CHANNEL_STEP + 1;
	first = SDR_FM_MIN_HZ;

	if ( seek )
	{
		first = SDR_FMChannel( tuning.Frequency ) + SDR_FM_CHANNEL_STEP;
		remaining--;
	}

	while( remaining )
	{
		if ( first > SDR_FM_MAX_HZ )
		{
			first = SDR_FM_MIN_HZ;
		}

		// Reuse the same tuner centers when starting partway through a slice.
		channels = ( first - SDR_FM_MIN_HZ ) / SDR_FM_CHANNEL_STEP;
		sliceFirst = first - ( channels % CHANNELS_PER_SLICE ) * SDR_FM_CHANNEL_STEP;
		// Keep scan centers between channels so a station never lands on the DC spike.
		tuning.Frequency = sliceFirst + ( CHANNELS_PER_SLICE - 1 ) * SDR_FM_CHANNEL_STEP / 2;
		last = MIN( sliceFirst + ( CHANNELS_PER_SLICE - 1 ) * SDR_FM_CHANNEL_STEP, SDR_FM_MAX_HZ );
		channels = MIN( ( last - first ) / SDR_FM_CHANNEL_STEP + 1, remaining );
		last = first + ( channels - 1 ) * SDR_FM_CHANNEL_STEP;

		ObtainSemaphore( &job->Lock );

		job->ScanFrequency = first;
		cancelled = job->Cancelled;

		ReleaseSemaphore( &job->Lock );

		if ( cancelled )
		{
			return ( RETURN_OK );
		}

		Signal( job->Owner, job->ProgressSignal );

		slice = (struct ScanSlice) { 0 };
		slice.Analyzer = &job->Analyzer;

		result = SDR_StreamIQStatus( reg, endpoint, &tuning, SLICE_BYTES, MeasureSlice, &slice, &status );

		if ( status.RepeatedBytes )
		{
			job->Failure = "Repeated I/Q from the receiver. FM search stopped.";

			return ( RETURN_FAIL );
		}

		if ( result != RETURN_OK )
		{
			return ( result );
		}

		for( bin = 0; bin < SPECTRUM_BINS; bin++ )
		{
			slice.Levels[bin] /= ANALYZED_BLOCKS;
		}

		for( station = first; station <= last; station += SDR_FM_CHANNEL_STEP )
		{
			score = SDR_ScoreFM( slice.Levels, tuning.Frequency, tuning.SampleRate, station );

			if ( ( seek ) && ( score ) )
			{
				job->FoundFrequency = station;

				return ( RETURN_OK );
			}

			if ( score > bestScore )
			{
				bestScore = score;
				best = station;
			}
		}

		remaining -= channels;
		first = last + SDR_FM_CHANNEL_STEP;
	}

	job->FoundFrequency = best;

	return ( RETURN_OK );
}

// --
