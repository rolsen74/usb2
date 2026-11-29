
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <math.h>
#include "Spectrum.h"

// --

#define FULL_CIRCLE 6.2831853071795864769f
#define SPECTRUM_AVERAGES 4U

// --

uint32_t
SDR_SpectrumFrequency( uint32_t center, uint32_t rate, uint32_t bin )
{
	return ( center - rate / 2 + bin * rate / SPECTRUM_BINS );
}

// --

uint32_t
SDR_FMChannel( uint32_t frequency )
{
	return ( ( frequency + SDR_FM_CHANNEL_STEP / 2 ) / SDR_FM_CHANNEL_STEP * SDR_FM_CHANNEL_STEP );
}

// --

uint32_t
SDR_ScoreFM( const uint8_t *levels, uint32_t center, uint32_t rate, uint32_t station )
{
	uint32_t start;
	uint32_t signal;
	uint32_t shoulder;
	uint32_t signalBins;
	uint32_t shoulderBins;
	uint32_t bin;
	uint32_t hz;
	uint32_t distance;
	uint32_t peak;
	uint32_t low;
	uint32_t high;
	uint32_t threshold;

	start = center - rate / 2;
	signal = 0;
	shoulder = 0;
	signalBins = 0;
	shoulderBins = 0;
	peak = 0;

	for( bin = 0; bin < SPECTRUM_BINS; bin++ )
	{
		hz = start + bin * rate / SPECTRUM_BINS;

		// Ignore the center spike from the receiver's I/Q DC offset.
		if ( ( hz > center - 12000 ) && ( hz < center + 12000 ) )
		{
			continue;
		}

		distance = ( hz >= station ) ? hz - station : station - hz;

		if ( distance <= 35000 )
		{
			signal += levels[bin];
			signalBins++;

			if ( levels[bin] > peak )
			{
				peak = levels[bin];
			}
		}
		else if ( ( distance >= 90000 ) && ( distance <= 140000 ) )
		{
			shoulder += levels[bin];
			shoulderBins++;
		}
	}

	if ( ( ! signalBins ) || ( ! shoulderBins ) )
	{
		return ( 0 );
	}

	signal /= signalBins;
	shoulder /= shoulderBins;

	if ( ( signal < SPECTRUM_RANGE - 64 ) || ( signal < shoulder + 7 ) )
	{
		return ( 0 );
	}

	threshold = ( peak > shoulder + 25 ) ? peak - 18 : shoulder + 7;
	low = station + 35000;
	high = station - 35000;

	// A single narrow carrier can clear the power threshold without carrying FM.
	for( bin = 0; bin < SPECTRUM_BINS; bin++ )
	{
		hz = start + bin * rate / SPECTRUM_BINS;

		if ( ( levels[bin] < threshold ) || ( hz < station - 35000 ) || ( hz > station + 35000 ) ||
			( ( hz > center - 12000 ) && ( hz < center + 12000 ) ) )
		{
			continue;
		}

		if ( hz < low )
		{
			low = hz;
		}

		if ( hz > high )
		{
			high = hz;
		}
	}

	return ( ( ( high >= low ) && ( high - low >= 18000 ) ) ? signal : 0 );
}

// --

void
SDR_InitSpectrum( struct SDRSpectrumAnalyzer *analyzer )
{
	uint32_t index;
	float angle;
	float sum;

	sum = 0;

	for( index = 0; index < SPECTRUM_BINS; index++ )
	{
		angle = FULL_CIRCLE * index / ( SPECTRUM_BINS - 1 );

		analyzer->Window[index] = 0.5f * ( 1.0f - cosf( angle ) );
		sum += analyzer->Window[index];
	}

	for( index = 0; index < SPECTRUM_BINS / 2; index++ )
	{
		angle = -FULL_CIRCLE * index / SPECTRUM_BINS;

		analyzer->Cos[index] = cosf( angle );

		analyzer->Sin[index] = sinf( angle );
	}

	analyzer->Normalization = 1.0f / ( 128.0f * sum * 128.0f * sum );
}

// --

static void
FFT( const struct SDRSpectrumAnalyzer *analyzer, const uint8_t *iq, float *power )
{
	float real[SPECTRUM_BINS];
	float imag[SPECTRUM_BINS];
	float r;
	float i;
	uint32_t index;
	uint32_t reversed;
	uint32_t mask;
	uint32_t width;
	uint32_t half;
	uint32_t base;
	uint32_t bin;
	uint32_t pair;
	uint32_t twiddle;

	reversed = 0;

	// Place the complex, windowed samples in bit-reversed order.
	for( index = 0; index < SPECTRUM_BINS; index++ )
	{
		real[reversed] = ( iq[index * 2] - 127.5f ) * analyzer->Window[index];
		imag[reversed] = ( iq[index * 2 + 1] - 127.5f ) * analyzer->Window[index];

		for( mask = SPECTRUM_BINS / 2; ( mask ) && ( reversed & mask ); mask >>= 1 )
		{
			reversed ^= mask;
		}

		reversed ^= mask;
	}

	for( width = 2; width <= SPECTRUM_BINS; width *= 2 )
	{
		half = width / 2;

		for( base = 0; base < SPECTRUM_BINS; base += width )
		{
			for( bin = base; bin < base + half; bin++ )
			{
				pair = bin + half;
				twiddle = ( bin - base ) * ( SPECTRUM_BINS / width );
				r = real[pair] * analyzer->Cos[twiddle] - imag[pair] * analyzer->Sin[twiddle];
				i = imag[pair] * analyzer->Cos[twiddle] + real[pair] * analyzer->Sin[twiddle];
				real[pair] = real[bin] - r;
				imag[pair] = imag[bin] - i;
				real[bin] += r;
				imag[bin] += i;
			}
		}
	}

	for( index = 0; index < SPECTRUM_BINS; index++ )
	{
		bin = index ^ ( SPECTRUM_BINS / 2 );
		power[index] += real[bin] * real[bin] + imag[bin] * imag[bin];
	}
}

// --

void
SDR_AnalyzeSpectrum( const struct SDRSpectrumAnalyzer *analyzer, const uint8_t *iq,
	uint32_t bytes, uint8_t *levels )
{
	float power[SPECTRUM_BINS];
	float scale;
	float level;
	uint32_t index;
	uint32_t count;

	count = bytes / ( SPECTRUM_BINS * 2 );

	if ( ! count )
	{
		return;
	}

	if ( count > SPECTRUM_AVERAGES )
	{
		count = SPECTRUM_AVERAGES;
	}

	for( index = 0; index < SPECTRUM_BINS; index++ )
	{
		power[index] = 0;
	}

	for( index = 0; index < count; index++ )
	{
		FFT( analyzer, iq + index * SPECTRUM_BINS * 2, power );
	}

	scale = analyzer->Normalization / count;

	for( index = 0; index < SPECTRUM_BINS; index++ )
	{
		level = power[index] * scale;

		// A floor of -80 dBFS avoids log(0) and bounds the plot.
		level = ( level > 1e-8f ) ? 10.0f * log10f( level ) + SPECTRUM_RANGE : 0;
		levels[index] = ( level >= SPECTRUM_RANGE ) ? SPECTRUM_RANGE : (uint8_t) ( level + 0.5f );
	}
}

// --
