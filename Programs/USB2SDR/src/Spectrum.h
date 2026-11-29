/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef USB2_SDR_SPECTRUM_H
#define USB2_SDR_SPECTRUM_H

#include <stdint.h>

#define SPECTRUM_BINS 512U
#define SPECTRUM_ROWS 64U
#define SPECTRUM_RANGE 80U
#define SDR_FM_CHANNEL_STEP 100000U

struct SDRSpectrumAnalyzer
{
	float Window[SPECTRUM_BINS];
	float Cos[SPECTRUM_BINS / 2];
	float Sin[SPECTRUM_BINS / 2];
	float Normalization;
};

void SDR_InitSpectrum( struct SDRSpectrumAnalyzer *analyzer );
void SDR_AnalyzeSpectrum( const struct SDRSpectrumAnalyzer *analyzer, const uint8_t *iq,
	uint32_t bytes, uint8_t *levels );
uint32_t SDR_SpectrumFrequency( uint32_t center, uint32_t rate, uint32_t bin );
uint32_t SDR_FMChannel( uint32_t frequency );
uint32_t SDR_ScoreFM( const uint8_t *levels, uint32_t center, uint32_t rate, uint32_t station );

#endif
