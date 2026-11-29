
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <string.h>
#include "SDR.h"

// --

U32
SDR_RepeatedIQ( const U8 *samples, U32 bytes )
{
	U32 period;
	U32 limit;

	if ( bytes < 128 )
	{
		return ( 0 );
	}

	limit = MIN( bytes / 4, 16384U );

	// Require four exact periods and match the entire block, including a partial tail.
	for( period = 2; period <= limit; period += 2 )
	{
		if ( ( samples[0] == samples[period] ) && ( samples[1] == samples[period + 1] ) &&
			( ! memcmp( samples, samples + period, bytes - period ) ) )
		{
			return ( period );
		}
	}

	return ( 0 );
}

// --

void
SDR_ReportRepeatedIQ( const struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	const U8 *samples, U32 period, U64 offset, U32 actual, U32 requested )
{
	U32 hash;
	U32 index;

	hash = 2166136261U;

	for( index = 0; index < period; index++ )
	{
		hash = ( hash ^ samples[index] ) * 16777619U;
	}

	Printf( "Repeated I/Q at byte %llu, period %lu bytes, fingerprint %08lx, Bulk IN $%02lx (%lu/%lu bytes).\n",
		(unsigned long long) offset, period, hash, (U32) endpoint, actual, requested );

	Printf( "Receiver function %lu, tuner $%02lx, %lu Hz, %lu samples/s, gain %ld, PPM %ld.\n",
		(U32) reg->FKT_ID, (U32) tuning->TunerAddress, tuning->Frequency, tuning->SampleRate, tuning->Gain, tuning->PPM );
}

// --
