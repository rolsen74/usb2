
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <stddef.h>

// --

static S8
GainQueryError( const struct AudioUnit *unit )
{
	struct USB2_IORequest *control;

	control = unit->Register->Res_Control->IORequests[0];

	return ( control->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached : AUDIO_ERR_GAIN_QUERY );
}

// --

SEC_CODE S32
Audio_ReadGainRanges( struct AudioUnit *unit, U8 interface, U8 entity, U16 selector, struct AudioGainRanges *gain )
{
	struct AudioGainSubrange *range;

	// One extra byte distinguishes an overlength reply at the range limit.
	U8 data[2 + 6 * AUDIO_GAIN_MAX_RANGES + 1];
	U32 actual;
	U32 idx;

	actual = Audio_EntityControl( unit, interface, entity, selector, 2, TRUE, data, sizeof( data ) );

	if ( actual < 2 )
	{
		return ( GainQueryError( unit ) );
	}

	gain->Count = data[0] | ( (U32) data[1] << 8 );

	if ( ( ! gain->Count ) || ( gain->Count > AUDIO_GAIN_MAX_RANGES ) || ( actual != 2 + 6 * gain->Count ) )
	{
		return ( AUDIO_ERR_GAIN_QUERY );
	}

	for ( idx = 0; idx < gain->Count; idx++ )
	{
		range = &gain->Ranges[idx];

		range->Minimum = Audio_GainValue( data + 2 + 6 * idx );

		range->Maximum = Audio_GainValue( data + 4 + 6 * idx );

		range->Step = Audio_GainValue( data + 6 + 6 * idx );

		if ( ( range->Minimum == AUDIO_GAIN_SILENCE ) || ( range->Maximum < range->Minimum ) ||
			( ( idx ) && ( gain->Ranges[idx - 1].Maximum >= range->Minimum ) ) ||
			( ( range->Minimum == range->Maximum ) ? ( range->Step != 0 ) : ( range->Step <= 0 ) ) )
		{
			return ( AUDIO_ERR_GAIN_QUERY );
		}
	}

	return ( 0 );
}

// --

SEC_CODE void
Audio_GainRanges( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioGainRanges gain;

	U8 data[2];
	U32 size;
	U16 selector;

	size = offsetof( struct AudioGainRanges, Ranges );

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < size ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( unit->Detached )
	{
		ioreq->io_Error = USB2Err_Device_Detached;

		return;
	}

	if ( ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) && ( unit->Protocol != AUDIO_PROTOCOL_UAC3 ) ) || ( ! unit->GainEntity ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->RawActive ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	selector = 0x0200 | unit->GainChannel;

	ioreq->io_Error = Audio_ReadGainRanges( unit, unit->GainInterface, unit->GainEntity, selector, &gain );

	if ( ioreq->io_Error )
	{
		return;
	}

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		ioreq->io_Error = IOERR_ABORTED;

		return;
	}

	size += gain.Count * sizeof( gain.Ranges[0] );

	if ( ioreq->io_Length < size )
	{
		ioreq->io_Actual = size;
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( Audio_EntityControl( unit, unit->GainInterface, unit->GainEntity, selector, 1, TRUE, data, 2 ) != 2 )
	{
		ioreq->io_Error = GainQueryError( unit );

		return;
	}

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		ioreq->io_Error = IOERR_ABORTED;

		return;
	}

	gain.Current = Audio_GainValue( data );

	CopyMem( &gain, ioreq->io_Data, size );

	ioreq->io_Actual = size;
}

// --
