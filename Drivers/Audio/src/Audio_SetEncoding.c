
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Audio_SetEncoding( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	U32 encoding;
	U32 previous;
	U32 rate;
	U32 preferred;
	U32 options;
	U8 alternate;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length != sizeof( encoding ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	CopyMem( ioreq->io_Data, & encoding, sizeof( encoding ) );

	if ( ! AudioPCM_SampleBytes( encoding ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( unit->IOStarted ) || ( unit->ReadActive ) || ( unit->WriteCount ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	preferred = ioreq->io_Offset;

	if ( ( unit->RateValid ) && ( encoding == unit->Format.Encoding ) &&
		( ( ! preferred ) || ( preferred == unit->Format.SampleRate ) ) )
	{
		ioreq->io_Actual = sizeof( encoding );

		return;
	}

	previous = unit->Format.Encoding;
	alternate = unit->AltNr;
	rate = unit->Format.SampleRate;

	options = Audio_EncodingOptions( unit, encoding, preferred );

	if ( ! options )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ( options & AUDIO_ENCODING_AT_PREFERRED_RATE ) && ( Audio_Configure( unit, encoding, 0, preferred ) ) ) ||
		( ( options & AUDIO_ENCODING_AT_ANY_RATE ) && ( Audio_Configure( unit, encoding, 0, 0 ) ) ) )
	{
		ioreq->io_Actual = sizeof( encoding );

		return;
	}

	if ( ( ! Audio_Configure( unit, previous, alternate, rate ) ) &&
		( ! Audio_Configure( unit, previous, alternate, 0 ) ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	ioreq->io_Error = IOERR_NOCMD;
}

// --
