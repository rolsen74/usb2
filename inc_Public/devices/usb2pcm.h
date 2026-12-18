/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2PCM_H
#define DEVICES_USB2PCM_H

#include <devices/usb2audio.h>

static inline U32
AudioPCM_SampleBytes( U32 encoding )
{
	switch( encoding )
	{
		case AUDIO_ENCODING_PCM_S8:
		case AUDIO_ENCODING_PCM_U8: return ( 1 );
		case AUDIO_ENCODING_PCM_S16LE: return ( 2 );
		case AUDIO_ENCODING_PCM_S24LE: return ( 3 );
		case AUDIO_ENCODING_PCM_S24_IN_32LE:
		case AUDIO_ENCODING_PCM_S32LE: return ( 4 );
	}

	return ( 0 );
}

static inline U32
AudioPCM_ValidBits( U32 encoding )
{
	return ( encoding == AUDIO_ENCODING_PCM_S24_IN_32LE ? 24 : AudioPCM_SampleBytes( encoding ) * 8 );
}

static inline U32
AudioPCM_FrameBytes( const struct AudioFormat *format )
{
	U32 bytes;

	bytes = AudioPCM_SampleBytes( format->Encoding );

	if ( ( ! bytes ) || ( format->Channels > ~0U / bytes ) )
	{
		return ( 0 );
	}

	return ( bytes * format->Channels );
}

// Samples are normalized to signed 32-bit, with the sign at bit 31.
static inline S32
AudioPCM_Decode( const U8 *data, U32 encoding, U32 bytes )
{
	U32 sample;
	U32 index;

	sample = 0;

	for( index = 0; index < bytes; index++ )
	{
		sample = ( sample >> 8 ) | ( (U32) data[index] << 24 );
	}

	if ( encoding == AUDIO_ENCODING_PCM_U8 )
	{
		sample ^= 0x80000000U;
	}
	else if ( encoding == AUDIO_ENCODING_PCM_S24_IN_32LE )
	{
		sample &= 0xffffff00U;
	}

	return ( (S32) sample );
}

static inline void
AudioPCM_Encode( U8 *data, U32 encoding, U32 bytes, S32 value )
{
	U32 sample;
	U32 index;

	sample = (U32) value;

	if ( encoding == AUDIO_ENCODING_PCM_U8 )
	{
		sample ^= 0x80000000U;
	}
	else if ( encoding == AUDIO_ENCODING_PCM_S24_IN_32LE )
	{
		sample &= 0xffffff00U;
	}

	sample >>= ( 4 - bytes ) * 8;

	for( index = 0; index < bytes; index++ )
	{
		data[index] = sample;
		sample >>= 8;
	}
}

static inline U32
AudioPCM_Peak( const struct AudioFormat *format, const U8 *data, U32 length )
{
	const U8 *sample;

	U32 sampleBytes;
	U32 frameBytes;
	U32 frames;
	U32 step;
	U32 frame;
	U32 channel;
	U32 peak;
	U32 magnitude;
	S32 value;

	frameBytes = AudioPCM_FrameBytes( format );

	if ( ( ! frameBytes ) || ( length < frameBytes ) )
	{
		return ( ~0U );
	}

	sampleBytes = frameBytes / format->Channels;
	frames = length / frameBytes;
	// Bound the metering work before replying to a large PCM write.
	step = ( frames - 1 ) / 256 + 1;
	peak = 0;

	for ( frame = 0; frame < frames; frame += MIN( step, frames - frame ) )
	{
		sample = data + frame * frameBytes;

		for ( channel = 0; channel < format->Channels; channel++ )
		{
			value = AudioPCM_Decode( sample, format->Encoding, sampleBytes );

			magnitude = ( value < 0 ) ? 0U - (U32) value : (U32) value;
			peak = MAX( peak, magnitude );
			sample += sampleBytes;
		}
	}

	return ( peak >> 16 );
}

#endif
