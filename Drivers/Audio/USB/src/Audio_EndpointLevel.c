
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static SEC_CODE U32
Audio_EndpointPeakWindow( struct AudioUnit *unit, U32 previous )
{
	U32 latest;
	U32 batch;
	U32 sequence;
	U32 pending;
	U32 sample;
	U32 peak;

	latest = __atomic_load_n( &unit->EndpointPeak, __ATOMIC_ACQUIRE );
	sequence = latest >> 16;
	pending = MIN( ( sequence - ( previous >> 16 ) ) & 0xffffU, AUDIO_ENDPOINT_PEAK_HISTORY );
	peak = latest & 0xffffU;

	while ( pending > 1 )
	{
		pending--;
		batch = ( sequence - pending ) & 0xffffU;

		sample = __atomic_load_n( &unit->EndpointPeaks[batch % AUDIO_ENDPOINT_PEAK_HISTORY], __ATOMIC_RELAXED );

		// PCM can advance and replace this entry while the mixer reads.
		if ( ( sample >> 16 ) == batch )
		{
			peak = MAX( peak, sample & 0xffffU );
		}
	}

	return ( ( latest & 0xffff0000U ) | peak );
}

// --

SEC_CODE void
Audio_EndpointLevel( struct AudioBase *base, struct IOStdReq *ioreq )
{
	struct AudioEndpointLevel *control;
	struct AudioUnit *unit;

	U32 level;
	U32 mask;

	ioreq->io_Actual = 0;
	ioreq->io_Error = IOERR_BADLENGTH;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length != sizeof( *control ) ) )
	{
		return;
	}

	control = ioreq->io_Data;
	mask = 0;

	if ( ioreq->io_Command == AUDIO_CMD_SET_ENDPOINT_LEVEL )
	{
		if ( ( ! control->Change ) ||
			( control->Change & ~( AUDIO_ENDPOINT_LEVEL_CHANGE_VOLUME | AUDIO_ENDPOINT_LEVEL_CHANGE_MUTE ) ) ||
			( ( control->Level & ~AUDIO_ENDPOINT_LEVEL_MUTED ) > AUDIO_ENDPOINT_LEVEL_FULL ) )
		{
			return;
		}

		if ( control->Change & AUDIO_ENDPOINT_LEVEL_CHANGE_VOLUME )
		{
			mask |= AUDIO_ENDPOINT_LEVEL_MUTED - 1;
		}

		if ( control->Change & AUDIO_ENDPOINT_LEVEL_CHANGE_MUTE )
		{
			mask |= AUDIO_ENDPOINT_LEVEL_MUTED;
		}
	}

	ioreq->io_Error = IOERR_OPENFAIL;

	ObtainSemaphore( &base->Semaphore );

	if ( ( Audio_EndpointFind( base, control->ID, &unit ) ) && ( unit->Endpoint.Direction == control->Direction ) &&
		( unit->Endpoint.Flags & AUDIO_ENDPOINT_INTEGER_PCM ) )
	{
		level = __atomic_load_n( &unit->EndpointLevel, __ATOMIC_RELAXED );

		if ( mask )
		{
			level = ( level & ~mask ) | ( control->Level & mask );

			__atomic_store_n( &unit->EndpointLevel, level, __ATOMIC_RELAXED );
		}

		control->Level = level;

		if ( ( ioreq->io_Command == AUDIO_CMD_GET_ENDPOINT_LEVEL ) && ( control->Change == AUDIO_ENDPOINT_LEVEL_READ_WINDOW ) )
		{
			control->Peak = Audio_EndpointPeakWindow( unit, control->Peak );
		}
		else
		{
			control->Peak = __atomic_load_n( &unit->EndpointPeak, __ATOMIC_RELAXED );
		}

		ioreq->io_Actual = sizeof( *control );
		ioreq->io_Error = 0;
	}

	ReleaseSemaphore( &base->Semaphore );
}

// --

SEC_CODE void
Audio_EndpointPeak( struct AudioUnit *unit, U32 peak )
{
	U32 sample;

	sample = __atomic_load_n( &unit->EndpointPeak, __ATOMIC_RELAXED );
	sample = ( ( sample + 0x10000U ) & 0xffff0000U ) | peak;

	__atomic_store_n( &unit->EndpointPeaks[( sample >> 16 ) % AUDIO_ENDPOINT_PEAK_HISTORY], sample, __ATOMIC_RELAXED );

	__atomic_store_n( &unit->EndpointPeak, sample, __ATOMIC_RELEASE );
}
