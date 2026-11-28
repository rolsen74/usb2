
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "USB2AHI.h"

// --

#define FILTER_CENTER ( USB2_AHI_FILTER_TAPS / 2 )
#define FILTER_SCALE 32768
#define FILTER_PI 3.14159265358979323846

static double
SinPi( double cycles )
{
	ULONG whole;
	double angle;
	double square;
	double sine;

	whole = (ULONG) cycles;
	cycles -= whole;
	angle = FILTER_PI * MIN( cycles, 1.0 - cycles );
	square = angle * angle;
	sine = angle * ( 1.0 + square * ( -1.0 / 6 + square * ( 1.0 / 120 +
		square * ( -1.0 / 5040 + square * ( 1.0 / 362880 - square / 39916800 ) ) ) ) );

	return ( ( whole & 1U ) ? -sine : sine );
}

// --

void
AHI_InitPlaybackFilter( struct AHIPlaybackFilter *filter, ULONG mixRate, ULONG outputRate )
{
	double kernel[FILTER_CENTER + 1];
	double cutoff;
	double sum;
	double phase;
	double window;
	double scaled;
	LONG total;
	ULONG index;
	ULONG channel;

	filter->Enabled = outputRate < mixRate;

	if ( ! filter->Enabled )
	{
		return;
	}

	// Use a Blackman-windowed sinc with room for transition below output Nyquist.
	cutoff = 0.8 * outputRate / mixRate;
	kernel[0] = cutoff;
	sum = cutoff;

	for( index = 1; index <= FILTER_CENTER; index++ )
	{
		phase = (double) index / FILTER_CENTER;
		window = 0.42 + 0.5 * SinPi( 0.5 + phase ) + 0.08 * SinPi( 0.5 + 2 * phase );

		kernel[index] = window * SinPi( cutoff * index ) / ( FILTER_PI * index );
		sum += 2 * kernel[index];
	}

	total = 0;

	for( index = 1; index <= FILTER_CENTER; index++ )
	{
		scaled = kernel[index] * FILTER_SCALE / sum;
		filter->Coefficients[index] = (LONG) ( scaled + ( scaled < 0 ? -0.5 : 0.5 ) );
		total += 2 * filter->Coefficients[index];
	}

	filter->Coefficients[0] = FILTER_SCALE - total;
	filter->Position = 0;

	for( channel = 0; channel < 2; channel++ )
	{
		for( index = 0; index < USB2_AHI_FILTER_TAPS * 2; index++ )
		{
			filter->History[channel][index] = 0;
		}
	}
}

// --

void
AHI_FilterFrame( struct AHIPlaybackFilter *filter, LONG *samples, ULONG channels )
{
	S32 *history;
	S64 sum;
	ULONG channel;
	ULONG index;
	ULONG position;

	position = filter->Position;

	for( channel = 0; channel < channels; channel++ )
	{
		history = filter->History[channel];
		history[position] = samples[channel];
		history[position + USB2_AHI_FILTER_TAPS] = samples[channel];
		history += position + 1 + FILTER_CENTER;
		sum = (S64) history[0] * filter->Coefficients[0];

		for( index = 1; index <= FILTER_CENTER; index++ )
		{
			sum += ( (S64) history[-(LONG) index] + history[index] ) * filter->Coefficients[index];
		}

		sum /= FILTER_SCALE;
		samples[channel] = MAX( -2147483647LL - 1, MIN( sum, 2147483647LL ) );
	}

	filter->Position = ( position + 1 ) % USB2_AHI_FILTER_TAPS;
}

// --
