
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
Audio_ScalePCM( U8 *data, U32 length, U32 encoding, U32 sampleBytes, U32 gain )
{
	S32 sample;

	// Use a 0 to 10000 range so combining two percentages keeps their full precision.
	while ( length >= sampleBytes )
	{
		sample = AudioPCM_Decode( data, encoding, sampleBytes );
		sample = (S32) ( (S64) sample * gain / ( AUDIO_ENDPOINT_LEVEL_FULL * AUDIO_ENDPOINT_LEVEL_FULL ) );

		AudioPCM_Encode( data, encoding, sampleBytes, sample );

		data += sampleBytes;
		length -= sampleBytes;
	}
}
