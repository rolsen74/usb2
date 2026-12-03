
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Audio_GainValue( const U8 *data )
{
	U32 word;

	word = data[0] | ( (U32) data[1] << 8 );

	return ( ( word & 0x8000 ) ? (S32) word - 65536 : (S32) word );
}

// --

static S32
GainControl( struct AudioUnit *unit, U8 code, S32 *value )
{
	U8 data[2];
	U32 read;

	read = !! ( code & REQTYPE_Read );
	data[0] = 0;
	data[1] = 0;

	if ( ! read )
	{
		data[0] = (U16) *value;
		data[1] = (U16) *value >> 8;
	}

	if ( ( unit->Protocol == AUDIO_PROTOCOL_UAC2 ) || ( unit->Protocol == AUDIO_PROTOCOL_UAC3 ) )
	{
		code = 1;
	}

	if ( Audio_EntityControl( unit, unit->GainInterface, unit->GainEntity,
		0x0200 | unit->GainChannel, code, read, data, sizeof( data ) ) != sizeof( data ) )
	{
		return ( FALSE );
	}

	*value = Audio_GainValue( data );

	return ( TRUE );
}

// --

static S32
GainRange( struct AudioUnit *unit, struct AudioGain *gain )
{
	U8 range[8];

	if ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) && ( unit->Protocol != AUDIO_PROTOCOL_UAC3 ) )
	{
		return ( ( GainControl( unit, 0x82, & gain->Minimum ) ) &&
			( GainControl( unit, 0x83, & gain->Maximum ) ) &&
			( GainControl( unit, 0x84, & gain->Step ) ) );
	}

	// The device API represents one range with one uniform step.
	if ( ( Audio_EntityControl( unit, unit->GainInterface, unit->GainEntity,
		0x0200 | unit->GainChannel, 2, TRUE, range, sizeof( range ) ) != sizeof( range ) ) ||
		( range[0] != 1 ) || ( range[1] ) )
	{
		return ( FALSE );
	}

	gain->Minimum = Audio_GainValue( range + 2 );

	gain->Maximum = Audio_GainValue( range + 4 );

	gain->Step = range[6] | ( (U32) range[7] << 8 );

	return ( TRUE );
}

// --

SEC_CODE void
Audio_GainCommand( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioGain *gain;

	S32 value;
	U32 size;

	if ( ( ! unit->GainEntity ) || ( ( ioreq->io_Command == AUDIO_CMD_SET_GAIN ) && ( ! unit->GainWritable ) ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->RawActive ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	size = ( ioreq->io_Command == AUDIO_CMD_GET_GAIN ) ? sizeof( *gain ) : sizeof( value );

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < size ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	gain = & unit->Gain;

	if ( ! unit->GainValid )
	{
		if ( ( ! GainRange( unit, gain ) ) || ( gain->Minimum > gain->Maximum ) ||
			( ( gain->Minimum != gain->Maximum ) && ( gain->Step <= 0 ) ) )
		{
			ioreq->io_Error = IOERR_NOCMD;

			return;
		}

		unit->GainValid = TRUE;
	}

	if ( ioreq->io_Command == AUDIO_CMD_GET_GAIN )
	{
		if ( ! GainControl( unit, 0x81, & gain->Current ) )
		{
			ioreq->io_Error = IOERR_NOCMD;

			return;
		}

		CopyMem( gain, ioreq->io_Data, size );
	}
	else
	{
		CopyMem( ioreq->io_Data, & value, size );

		if ( ( value < gain->Minimum ) || ( value > gain->Maximum ) ||
			( ( gain->Step > 0 ) && ( ( value - gain->Minimum ) % gain->Step ) ) )
		{
			ioreq->io_Error = IOERR_BADADDRESS;

			return;
		}

		if ( ! GainControl( unit, 0x01, & value ) )
		{
			ioreq->io_Error = IOERR_UNITBUSY;

			return;
		}
	}

	ioreq->io_Actual = size;
}

// --
