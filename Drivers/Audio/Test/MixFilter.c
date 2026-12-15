
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <math.h>
#include "MixTest.h"

// --

#define MIX_FILTER_PI 3.14159265358979323846
#define MIX_FILTER_SCALE 16384

// --

const struct MixFilter *
Mix_PrepareFilter( struct MixStream *stream, U32 route, U32 outputRate )
{
	struct MixFilter *filter;

	double window[MIX_FILTER_TAPS];
	double kernel[MIX_FILTER_TAPS];
	double cutoff;
	double angle;
	double fraction;
	double offset;
	double sum;
	double scaled;
	U32 phase;
	U32 tap;
	S32 total;

	if ( ! Mix_NeedsFilter( stream->Status.Rate, outputRate ) )
	{
		return ( NULL );
	}

	filter = & stream->Filters[route - 1];

	if ( ( filter->SourceRate == stream->Status.Rate ) && ( filter->OutputRate == outputRate ) )
	{
		return ( filter );
	}

	filter->SourceRate = stream->Status.Rate;
	filter->OutputRate = outputRate;
	cutoff = 0.9 * outputRate / stream->Status.Rate;

	for( tap = 0; tap < MIX_FILTER_TAPS; tap++ )
	{
		angle = MIX_FILTER_PI * ( (S32) tap - (S32) MIX_FILTER_RADIUS ) / MIX_FILTER_RADIUS;

		window[tap] = 0.42 + 0.5 * cos( angle ) + 0.08 * cos( 2 * angle );
	}

	for( phase = 0; phase <= MIX_FILTER_PHASES; phase++ )
	{
		sum = 0;
		fraction = (double) phase / MIX_FILTER_PHASES;

		for( tap = 0; tap < MIX_FILTER_TAPS; tap++ )
		{
			if ( ( ! phase ) && ( tap > MIX_FILTER_RADIUS ) )
			{
				kernel[tap] = kernel[2 * MIX_FILTER_RADIUS - tap];
			}
			else
			{
				offset = (S32) tap - (S32) MIX_FILTER_RADIUS - fraction;
				angle = MIX_FILTER_PI * offset;

				kernel[tap] = window[tap] * ( angle ? sin( cutoff * angle ) / angle : cutoff );
			}

			sum += kernel[tap];
		}

		total = 0;

		for( tap = 0; tap < MIX_FILTER_TAPS; tap++ )
		{
			scaled = kernel[tap] * MIX_FILTER_SCALE / sum;
			filter->Taps[phase][tap] = (S32) ( scaled + ( scaled < 0 ? -0.5 : 0.5 ) );
			total += filter->Taps[phase][tap];
		}

		// Keep the response at DC exact for every fractional phase.
		filter->Taps[phase][MIX_FILTER_RADIUS] += MIX_FILTER_SCALE - total;
	}

	return ( filter );
}

// --

static void
Mix_FilterCentered( const S16 (*window)[MIX_CHANNELS], const S16 *coefficients, S32 *values )
{
	const S16 (*other)[MIX_CHANNELS];

	U32 tap;
	S32 left;
	S32 right;

	other = window + 2 * MIX_FILTER_RADIUS;
	left = 0;
	right = 0;

	for( tap = 0; tap < MIX_FILTER_RADIUS; tap++ )
	{
		left += ( ( *window )[0] + ( *other )[0] ) * coefficients[tap];
		right += ( ( *window )[1] + ( *other )[1] ) * coefficients[tap];
		window++;
		other--;
	}

	left += ( *window )[0] * coefficients[MIX_FILTER_RADIUS];
	right += ( *window )[1] * coefficients[MIX_FILTER_RADIUS];
	values[0] = left / MIX_FILTER_SCALE;
	values[1] = right / MIX_FILTER_SCALE;
}

// --

void
Mix_FilterFrame( const struct MixStream *stream, const struct MixFilter *filter, S32 *values )
{
	const S16 *coefficients;
	const S16 *samples;
	const S16 (*window)[MIX_CHANNELS];

	U32 shift;
	U32 phase;
	U32 start;
	U32 first;
	U32 end;
	U32 tap;
	U32 index;
	U32 contiguous;
	S32 padding;
	S32 left;
	S32 right;

	shift = MIX_PHASE_BITS - MIX_FILTER_PHASE_BITS;
	phase = ( stream->Phase + ( 1U << ( shift - 1 ) ) ) >> shift;
	coefficients = filter->Taps[phase];

	// Phase zero has symmetric taps. Pair samples when the entire window is available.
	if ( ( ! phase ) && ( stream->History == MIX_FILTER_RADIUS ) && ( stream->Status.Frames > MIX_FILTER_RADIUS ) &&
		( stream->Read >= MIX_FILTER_RADIUS ) && ( stream->Read < MIX_QUEUE_FRAMES - MIX_FILTER_RADIUS ) )
	{
		Mix_FilterCentered( & stream->Queue[stream->Read - MIX_FILTER_RADIUS], coefficients, values );

		return;
	}

	start = stream->Read - MIX_FILTER_RADIUS;
	first = MIX_FILTER_RADIUS - stream->History;
	end = MIN( MIX_FILTER_TAPS, MIX_FILTER_RADIUS + stream->Status.Frames );
	left = 0;
	right = 0;

	// Extend the nearest sample at stream boundaries and short drain tails.
	if ( first )
	{
		padding = 0;

		for( tap = 0; tap < first; tap++ )
		{
			padding += coefficients[tap];
		}

		samples = stream->Queue[( start + first ) % MIX_QUEUE_FRAMES];
		left = samples[0] * padding;
		right = samples[1] * padding;
	}

	tap = first;

	while( tap < end )
	{
		index = ( start + tap ) % MIX_QUEUE_FRAMES;
		window = & stream->Queue[index];
		contiguous = MIN( end, tap + MIX_QUEUE_FRAMES - index );

		for( ; tap < contiguous; tap++ )
		{
			left += ( *window )[0] * coefficients[tap];
			right += ( *window )[1] * coefficients[tap];
			window++;
		}
	}

	if ( end < MIX_FILTER_TAPS )
	{
		padding = 0;

		for( tap = end; tap < MIX_FILTER_TAPS; tap++ )
		{
			padding += coefficients[tap];
		}

		samples = stream->Queue[( start + end - 1 ) % MIX_QUEUE_FRAMES];
		left += samples[0] * padding;
		right += samples[1] * padding;
	}

	values[0] = left / MIX_FILTER_SCALE;
	values[1] = right / MIX_FILTER_SCALE;
}

// --
