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

SEC_CODE S8
Audio_Read_Reply( struct AudioUnit *unit, S8 error )
{
	struct IOStdReq *ioreq;

	U32 peak;
	U32 sampleBytes;
	U32 level;

	ioreq = unit->ReadActive;

	if ( ! ioreq )
	{
		return ( error );
	}

	unit->ReadActive = NULL;
	peak = ~0U;

	if ( ( ! error ) && ( unit->DataUsed ) )
	{
		sampleBytes = AudioPCM_SampleBytes( unit->Format.Encoding );
		level = __atomic_load_n( &unit->EndpointLevel, __ATOMIC_RELAXED );

		if ( ( sampleBytes ) && ( level != AUDIO_ENDPOINT_LEVEL_FULL ) )
		{
			level = ( level & AUDIO_ENDPOINT_LEVEL_MUTED ) ? 0 : level;

			Audio_ScalePCM( ioreq->io_Data, unit->DataUsed, unit->Format.Encoding, sampleBytes, level * AUDIO_ENDPOINT_LEVEL_FULL );
		}

		peak = AudioPCM_Peak( &unit->Format, ioreq->io_Data, unit->DataUsed );
	}

	ObtainSemaphore( & unit->Base->Semaphore );

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		error = IOERR_ABORTED;
	}

	ioreq->io_Error = ( ! error && unit->ReadDiscontinuity ) ? AUDIO_ERR_SHORT_READ : error;
	ioreq->io_Actual = unit->DataUsed;
	unit->DataUsed = 0;
	unit->ReadDiscontinuity = FALSE;

	if ( ( ! error ) && ( peak != ~0U ) )
	{
		Audio_EndpointPeak( unit, peak );

		USB2_Attr_Set( 0, USB2Tag_Attr_AudioCapturePeak, &peak, sizeof( peak ) );
	}

	ReplyMsg( (PTR) ioreq );

	ReleaseSemaphore( & unit->Base->Semaphore );

	return ( error );
}

// --
