/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define AUDIO_SPLIT_PAYLOAD 188U

SEC_CODE U32
Audio_StreamEncoding( U8 pcm, U32 bytes, U32 bits )
{
	if ( pcm == 2 )
	{
		return ( ( ( bytes == 1 ) && ( bits == 8 ) ) ? AUDIO_ENCODING_PCM_U8 : 0 );
	}

	switch( pcm )
	{
		case 3: return ( ( bytes == 4 && bits == 32 ) ? AUDIO_ENCODING_PCM_FLOAT32LE : 0 );
		case 4: return ( ( bytes == 1 && bits == 8 ) ? AUDIO_ENCODING_ALAW : 0 );
		case 5: return ( ( bytes == 1 && bits == 8 ) ? AUDIO_ENCODING_MULAW : 0 );
		case 6: return ( ( bytes == 8 && bits == 64 ) ? AUDIO_ENCODING_DSD_LE64 : 0 );
		case 7: return ( ( bytes == 2 && bits == 16 ) ? AUDIO_ENCODING_IEC61937_LE16 : 0 );
	}

	if ( pcm != 1 )
	{
		return ( 0 );
	}

	switch( bytes )
	{
		case 1: return ( bits == 8 ? AUDIO_ENCODING_PCM_S8 : 0 );
		case 2: return ( bits == 16 ? AUDIO_ENCODING_PCM_S16LE : 0 );
		case 3: return ( bits == 24 ? AUDIO_ENCODING_PCM_S24LE : 0 );
		case 4:
		{
			if ( bits == 24 )
			{
				return ( AUDIO_ENCODING_PCM_S24_IN_32LE );
			}

			return ( bits == 32 ? AUDIO_ENCODING_PCM_S32LE : 0 );
		}
	}

	return ( 0 );
}

// --

SEC_CODE U32
Audio_StreamSampleBytes( U32 encoding )
{
	switch( encoding )
	{
		case AUDIO_ENCODING_USB_PACKETS: return ( 1 );
		case AUDIO_ENCODING_PCM_FLOAT32LE: return ( 4 );
		case AUDIO_ENCODING_ALAW:
		case AUDIO_ENCODING_MULAW: return ( 1 );
		case AUDIO_ENCODING_DSD_LE64: return ( 8 );
		case AUDIO_ENCODING_IEC61937_LE16: return ( 2 );
	}

	return ( AudioPCM_SampleBytes( encoding ) );
}

// --
