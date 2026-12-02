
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

SEC_CODE S32
Audio_ReadClockSourceRate( struct AudioUnit *unit, const struct AudioClockPath *clock_path, U32 *value )
{
	U8 rate[4];

	if ( Audio_EntityControl( unit, clock_path->Interface, clock_path->Entity, 0x0100, 1, TRUE, rate, sizeof( rate ) ) != sizeof( rate ) )
	{
		return ( FALSE );
	}

	*value = ReadLE32( rate );

	return ( TRUE );
}

// --

SEC_CODE U32
Audio_ClockEffectiveRate( struct AudioUnit *unit, U32 source_rate )
{
	U32 value;

	return ( Audio_ClockScaleRate( source_rate, unit->Clock.Numerator, unit->Clock.Denominator, &value ) ? value : 0 );
}

// --

static S32
ReadClockRate( struct AudioUnit *unit, const struct AudioClockPath *clock_path, U32 *value )
{
	U32 source_rate;

	if ( ! Audio_ReadClockSourceRate( unit, clock_path, &source_rate ) )
	{
		return ( FALSE );
	}

	return ( Audio_ClockScaleRate( source_rate, clock_path->Numerator, clock_path->Denominator, value ) );
}

// --

static S32
ReadCurrentPath( struct AudioUnit *unit, struct AudioClockPath *clock_path )
{
	U32 config_size;

	if ( USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_ConfigSize,
		&config_size, sizeof( config_size ) ) != sizeof( config_size ) )
	{
		return ( FALSE );
	}

	return ( Audio_FindClock( unit, config_size, unit->TerminalLink, unit->EndPoint, clock_path ) );
}

// --

static S32
ClockPathMatches( struct AudioUnit *unit )
{
	struct AudioClockPath current;

	if ( ! unit->Clock.HasSelector )
	{
		return ( TRUE );
	}

	if ( ! ReadCurrentPath( unit, &current ) )
	{
		return ( FALSE );
	}

	return ( ( current.Interface == unit->Clock.Interface ) && ( current.Entity == unit->Clock.Entity ) &&
		( current.Numerator == unit->Clock.Numerator ) && ( current.Denominator == unit->Clock.Denominator ) );
}

// --

SEC_CODE U32
Audio_ClockRate( struct AudioUnit *unit )
{
	U32 value;

	return ( ( ( ClockPathMatches( unit ) ) && ( ReadClockRate( unit, &unit->Clock, &value ) ) ) ? value : 0 );
}

// --

SEC_CODE void
Audio_QueryClockRate( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct USB2_IORequest *control;
	struct AudioClockPath clock_path;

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

	if ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) || ( ! unit->Clock.Entity ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ! unit->Stream ) || ( unit->ReadActive ) || ( unit->ReadCount ) || ( unit->WriteCount ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	control = unit->Register->Res_Control->IORequests[0];
	control->io_Error = 0;

	if ( ( ! ReadCurrentPath( unit, &clock_path ) ) ||
		( ! ReadClockRate( unit, &clock_path, &value ) ) )
	{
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

	if ( ! unit->Clock.Writable )
	{
		return;
	}

	bytes = Audio_EntityControl( unit, unit->Clock.Interface, unit->Clock.Entity, 0x0100, 2, TRUE, buffer, sizeof( buffer ) );

	if ( bytes < 2 )
	{
		return;
	}

	count = buffer[0] | ( (U32) buffer[1] << 8 );

	if ( ( count > AUDIO_CLOCK_RANGE_LIMIT ) || ( bytes != 2 + count * 12 ) )
	{
		return;
	}

	for( index = 0; index < count; index++ )
	{
		offset = 2 + 12 * index;

		minimum = ReadLE32( & buffer[offset] );

		maximum = ReadLE32( & buffer[offset + 4] );

		resolution = ReadLE32( & buffer[offset + 8] );

		if ( ( ! maximum ) || ( minimum > maximum ) || ( ( minimum != maximum ) && ( ! resolution ) ) )
		{
			continue;
		}

		// Zero Hz is not a usable stream rate. Keep later points on the same grid.
		if ( ! minimum )
		{
			minimum = resolution;

			if ( minimum > maximum )
			{
				continue;
			}
		}

		range = & unit->ClockRanges[unit->ClockRangeCount];
		range->Minimum = minimum;
		range->Maximum = maximum;
		range->Resolution = resolution;

		if ( Audio_ClockScaleRange( unit, range ) )
		{
			unit->ClockRangeCount++;
		}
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

static S32
ProgramClockSource( struct AudioUnit *unit, U32 source_rate )
{
	U8 data[4];

	if ( ! unit->Clock.Writable )
	{
		return ( FALSE );
	}

	data[0] = source_rate;
	data[1] = source_rate >> 8;
	data[2] = source_rate >> 16;
	data[3] = source_rate >> 24;

	return ( Audio_EntityControl( unit, unit->Clock.Interface, unit->Clock.Entity, 0x0100, 1, FALSE, data, sizeof( data ) ) == sizeof( data ) );
}

// --

static S32
RestoreClockSource( struct AudioUnit *unit, U32 source_rate )
{
	U32 rate;

	if ( ( Audio_ReadClockSourceRate( unit, &unit->Clock, &rate ) ) && ( rate == source_rate ) )
	{
		return ( TRUE );
	}

	return ( ( ProgramClockSource( unit, source_rate ) ) &&
		( Audio_ReadClockSourceRate( unit, &unit->Clock, &rate ) ) && ( rate == source_rate ) );
}

// --

SEC_CODE S32
Audio_ClockRestore( struct AudioUnit *unit )
{
	return ( RestoreClockSource( unit, unit->ClockOriginalSourceRate ) );
}

// --

SEC_CODE S32
Audio_ClockSetRate( struct AudioUnit *unit, U32 rate )
{
	U32 source_rate;
	U32 previous_source;
	S32 was_active;
	S32 recover;
	S32 attempted;
	S32 written;

	if ( ! unit->ClockRangeCount )
	{
		return ( rate == unit->Format.SampleRate );
	}

	if ( ( ! rate ) || ( ! Audio_ClockScaleRate( rate, unit->Clock.Denominator, unit->Clock.Numerator, &source_rate ) ) )
	{
		return ( FALSE );
	}

	was_active = unit->ActiveAlt;
	recover = ( was_active ) || ( unit->Stream );
	previous_source = 0;

	if ( recover )
	{
		if ( ( ! ClockPathMatches( unit ) ) || ( ! Audio_ReadClockSourceRate( unit, &unit->Clock, &previous_source ) ) )
		{
			return ( FALSE );
		}

		if ( ( was_active ) && ( previous_source == source_rate ) )
		{
			return ( TRUE );
		}
	}

	if ( ( was_active ) && ( ! USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, 0 ) ) )
	{
		return ( FALSE );
	}

	unit->ActiveAlt = FALSE;

	attempted = ClockPathMatches( unit );

	written = ( attempted ) && ( ProgramClockSource( unit, source_rate ) );

	if ( written )
	{
		unit->ActiveAlt = USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, unit->AltNr ) != 0;
	}

	if ( ( written ) && ( unit->ActiveAlt ) && ( Audio_ClockRate( unit ) == rate ) )
	{
		return ( TRUE );
	}

	// Initial configuration restores its saved source after discarding the alternate.
	if ( ! recover )
	{
		return ( FALSE );
	}

	if ( attempted )
	{
		if ( ( unit->ActiveAlt ) && ( ! USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, 0 ) ) )
		{
			return ( FALSE );
		}

		unit->ActiveAlt = FALSE;

		// Restore the physical source even if the device has switched to another one.
		if ( ! RestoreClockSource( unit, previous_source ) )
		{
			return ( FALSE );
		}
	}

	if ( ( was_active ) && ( ! unit->ActiveAlt ) )
	{
		unit->ActiveAlt = USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, unit->AltNr ) != 0;
	}

	return ( FALSE );
}

// --
