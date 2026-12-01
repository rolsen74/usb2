
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U32
ReadLE32( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

static S32
ReadClockRate( struct AudioUnit *unit, U32 *value )
{
	U8 rate[4];

	if ( Audio_EntityControl( unit, unit->ClockInterface, unit->ClockEntity, 0x0100, 1, TRUE, rate, sizeof( rate ) ) != sizeof( rate ) )
	{
		return ( FALSE );
	}

	*value = ReadLE32( rate );

	return ( TRUE );
}

// --

SEC_CODE U32
Audio_ClockRate( struct AudioUnit *unit )
{
	U32 value;

	return ( ReadClockRate( unit, &value ) ? value : 0 );
}

// --

SEC_CODE void
Audio_QueryClockRate( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct USB2_IORequest *control;

	U32 value;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( value ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( unit->Detached )
	{
		ioreq->io_Error = USB2Err_Device_Detached;

		return;
	}

	if ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) || ( ! unit->ClockEntity ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ! unit->Stream ) || ( unit->ReadActive ) || ( unit->ReadCount ) || ( unit->WriteCount ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	if ( ! ReadClockRate( unit, &value ) )
	{
		control = unit->Register->Res_Control->IORequests[0];
		ioreq->io_Error = control->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached : AUDIO_ERR_CLOCK_QUERY;

		return;
	}

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		ioreq->io_Error = IOERR_ABORTED;

		return;
	}

	CopyMem( &value, ioreq->io_Data, sizeof( value ) );

	ioreq->io_Actual = sizeof( value );
}

// --

SEC_CODE void
Audio_ClockRanges( struct AudioUnit *unit )
{
	struct AudioClockRange *range;

	U8 buffer[2 + 12 * AUDIO_CLOCK_RANGE_LIMIT];
	U32 bytes;
	U32 count;
	U32 index;
	U32 offset;
	U32 minimum;
	U32 maximum;
	U32 resolution;

	unit->ClockRangeCount = 0;

	if ( ! unit->ClockWritable )
	{
		return;
	}

	bytes = Audio_EntityControl( unit, unit->ClockInterface, unit->ClockEntity, 0x0100, 2, TRUE, buffer, sizeof( buffer ) );

	if ( bytes < 2 )
	{
		return;
	}

	count = buffer[0] | ( (U32) buffer[1] << 8 );

	if ( ( count > AUDIO_CLOCK_RANGE_LIMIT ) || ( bytes < 2 + count * 12 ) )
	{
		return;
	}

	for( index = 0; index < count; index++ )
	{
		offset = 2 + 12 * index;

		minimum = ReadLE32( & buffer[offset] );

		maximum = ReadLE32( & buffer[offset + 4] );

		resolution = ReadLE32( & buffer[offset + 8] );

		if ( ( ! minimum ) || ( minimum > maximum ) || ( ( minimum != maximum ) && ( ! resolution ) ) )
		{
			continue;
		}

		range = & unit->ClockRanges[unit->ClockRangeCount++];
		range->Minimum = minimum;
		range->Maximum = maximum;
		range->Resolution = resolution;
	}
}

// --

SEC_CODE S32
Audio_ClockSupportsRate( struct AudioUnit *unit, U32 rate )
{
	struct AudioClockRange *range;

	U32 index;

	if ( rate == unit->Format.SampleRate )
	{
		return ( TRUE );
	}

	for( index = 0; index < unit->ClockRangeCount; index++ )
	{
		range = & unit->ClockRanges[index];

		if ( ( rate >= range->Minimum ) && ( rate <= range->Maximum ) &&
			( ( ! range->Resolution ) || ( ! ( ( rate - range->Minimum ) % range->Resolution ) ) ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static void
AddClockRate( struct AudioUnit *unit, U32 rate )
{
	struct AudioEndpoint *endpoint;

	U32 index;

	endpoint = & unit->Endpoint;

	if ( ( endpoint->RateCount == AUDIO_ENDPOINT_MAX_RATES ) || ( ! Audio_Rate_Valid( unit, rate ) ) )
	{
		return;
	}

	for( index = 0; index < endpoint->RateCount; index++ )
	{
		if ( endpoint->Rates[index] == rate )
		{
			return;
		}
	}

	endpoint->Rates[endpoint->RateCount++] = rate;
}

// --

SEC_CODE void
Audio_ClockEndpointRates( struct AudioUnit *unit )
{
	SEC_RODATA static const U32 common[] =
	{
		8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000,
		88200, 96000, 176400, 192000, 352800, 384000
	};

	struct AudioClockRange *range;

	U32 index;
	U32 item;
	U32 count;

	unit->Endpoint.Rates[0] = unit->Format.SampleRate;
	unit->Endpoint.RateCount = 1;

	for( index = 0; index < unit->ClockRangeCount; index++ )
	{
		range = & unit->ClockRanges[index];

		AddClockRate( unit, range->Minimum );

		if ( range->Resolution )
		{
			count = ( range->Maximum - range->Minimum ) / range->Resolution;

			if ( count < AUDIO_ENDPOINT_MAX_RATES )
			{
				for( item = 1; item <= count; item++ )
				{
					AddClockRate( unit, range->Minimum + item * range->Resolution );
				}
			}
			else
			{
				AddClockRate( unit, range->Minimum + count * range->Resolution );
			}
		}
	}

	for( index = 0; index < sizeof( common ) / sizeof( common[0] ); index++ )
	{
		AddClockRate( unit, common[index] );
	}
}

// --

SEC_CODE S32
Audio_ClockProgram( struct AudioUnit *unit, U32 rate )
{
	U8 data[4];

	data[0] = rate;
	data[1] = rate >> 8;
	data[2] = rate >> 16;
	data[3] = rate >> 24;

	return ( Audio_EntityControl( unit, unit->ClockInterface, unit->ClockEntity, 0x0100, 1, FALSE, data, sizeof( data ) ) == sizeof( data ) );
}

// --

SEC_CODE S32
Audio_ClockSetRate( struct AudioUnit *unit, U32 rate )
{
	S32 written;

	if ( ! unit->ClockRangeCount )
	{
		return ( rate == unit->Format.SampleRate );
	}

	if ( ( unit->ActiveAlt ) && ( Audio_ClockRate( unit ) == rate ) )
	{
		return ( TRUE );
	}

	if ( ( unit->ActiveAlt ) && ( ! USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, 0 ) ) )
	{
		return ( FALSE );
	}

	unit->ActiveAlt = FALSE;

	written = Audio_ClockProgram( unit, rate );

	if ( ! USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, unit->AltNr ) )
	{
		return ( FALSE );
	}

	unit->ActiveAlt = TRUE;

	return ( ( written ) && ( Audio_ClockRate( unit ) == rate ) );
}

// --
