
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include "SDRTest.h"

// --

static S32
StoreIQ( PTR context, const U8 *samples, U32 bytes )
{
	U8 **next;

	next = context;

	CopyMem( (PTR) samples, *next, bytes );

	*next += bytes;

	return ( TRUE );
}

// --

S32
SDR_CaptureIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning, U8 *samples, U32 bytes )
{
	U8 *next;
	U32 index;
	U8 low;
	U8 high;
	S32 result;

	next = samples;

	Printf( "Capturing %lu s at %lu Hz, %lu samples/s...\n",
		bytes / ( tuning->SampleRate * 2 ), tuning->Frequency, tuning->SampleRate );

	result = SDR_StreamIQ( reg, endpoint, tuning, bytes, StoreIQ, & next );

	if ( result == RETURN_FAIL )
	{
		return ( result );
	}

	low = 255;
	high = 0;

	for( index = 0; index < bytes; index++ )
	{
		low = MIN( low, samples[index] );
		high = MAX( high, samples[index] );
	}

	Printf( "Captured %lu bytes of unsigned 8-bit I/Q (sample range %lu-%lu).\n",
		bytes, (U32) low, (U32) high );

	return ( ( low == high ) ? RETURN_WARN : result );
}

// --
