#ifndef USB2_SDR_FM_H
#define USB2_SDR_FM_H

#include "SDR.h"

#define SDR_FM_AUDIO_RATE	48000U
#define SDR_FM_BLOCK_PAIRS	32768U
#define SDR_FM_MIN_HZ		87500000U
#define SDR_FM_MAX_HZ		108000000U
#define SDR_FM_MIN_DB		(-60)
#define SDR_FM_MAX_DB		0
#define SDR_FM_DEFAULT_DB	(-34)
#define SDR_OUTPUT_AUTO		(~0U)

struct SDRFMDecoder;

struct SDRFMMonitor
{
	SDR_IQSink Samples;
	PTR Context;
	const char *Failure;
};

struct SDRFMDecoder *SDR_CreateFMDecoder( U32 sampleRate, U32 audioRate );
// Consumes up to SDR_FM_BLOCK_PAIRS and returns the number of mono PCM16 frames.
U32 SDR_ProcessFM( struct SDRFMDecoder *decoder, const U8 *iq, U32 pairs, U8 *pcm );
S32 SDR_ListenFM( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	U32 output, S32 volumeDB, struct SDRFMMonitor *monitor );

#endif
