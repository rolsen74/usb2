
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

SEC_CODE S32
Audio_CurrentClockPath( struct AudioUnit *unit, struct AudioClockPath *clock_path )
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

	if ( ( ! unit->Clock.HasSelector ) && ( ! unit->Clock.MultiplierCount ) )
	{
		return ( TRUE );
	}

	if ( ! Audio_CurrentClockPath( unit, &current ) )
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

	if ( ( ! AUDIO_CLOCK_ENTITIES( unit ) ) || ( ! unit->Clock.Entity ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ( ! unit->Stream ) && ( ! unit->ClockFault ) ) || ( unit->ReadActive ) || ( unit->ReadCount ) || ( unit->WriteCount ) || ( unit->RawActive ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	control = unit->Register->Res_Control->IORequests[0];
	control->io_Error = 0;

	if ( ( ! Audio_CurrentClockPath( unit, &clock_path ) ) ||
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

SEC_CODE S32
Audio_AlternateRate( const struct AudioUnit *unit, U32 rate )
{
	U32 index;

	for( index = 0; index < unit->ASRateCount; index++ )
	{
		if ( ( rate >= unit->ASRates[index].Minimum ) && ( rate <= unit->ASRates[index].Maximum ) )
		{
			return ( TRUE );
		}
	}

	return ( ! unit->ASRateCount );
}

// --

static void
StoreClockRange( struct AudioUnit *unit, const struct AudioClockRange *range )
{
	struct AudioClockRange clipped;

	U32 index;
	U64 minimum;
	U32 maximum;

	if ( ! unit->ASRateCount )
	{
		unit->ClockRanges[unit->ClockRangeCount++] = *range;

		return;
	}

	for( index = 0; ( index < unit->ASRateCount ) && ( unit->ClockRangeCount < AUDIO_CLOCK_RANGE_LIMIT ); index++ )
	{
		minimum = MAX( range->Minimum, unit->ASRates[index].Minimum );
		maximum = MIN( range->Maximum, unit->ASRates[index].Maximum );

		if ( minimum > maximum )
		{
			continue;
		}

		if ( range->Resolution )
		{
			minimum = range->Minimum + ( ( minimum - range->Minimum + range->Resolution - 1 ) /
				range->Resolution ) * range->Resolution;
			maximum -= ( maximum - range->Minimum ) % range->Resolution;
		}

		if ( minimum <= maximum )
		{
			clipped.Minimum = minimum;
			clipped.Maximum = maximum;
			clipped.Resolution = range->Resolution;
			unit->ClockRanges[unit->ClockRangeCount++] = clipped;
		}
	}
}

// --

SEC_CODE void
Audio_ClockRanges( struct AudioUnit *unit )
{
	struct AudioClockRange range;

	U8 buffer[2 + 12 * AUDIO_CLOCK_RANGE_LIMIT];
	U32 bytes;
	U32 count;
	U32 index;
	U32 offset;
	U32 stride;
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
	stride = unit->Clock.RangeValues ? 4 : 12;

	if ( ( count > AUDIO_CLOCK_RANGE_LIMIT ) || ( bytes != 2 + count * stride ) )
	{
		return;
	}

	for( index = 0; ( index < count ) && ( unit->ClockRangeCount < AUDIO_CLOCK_RANGE_LIMIT ); index++ )
	{
		offset = 2 + stride * index;

		minimum = ReadLE32( & buffer[offset] );

		maximum = minimum;
		resolution = 0;

		if ( ! unit->Clock.RangeValues )
		{
			maximum = ReadLE32( & buffer[offset + 4] );

			resolution = ReadLE32( & buffer[offset + 8] );
		}

		if ( ( ! maximum ) || ( minimum > maximum ) ||
			( ( minimum != maximum ) && ( ! resolution ) && ( unit->Protocol != AUDIO_PROTOCOL_UAC4 ) ) )
		{
			continue;
		}

		// Zero Hz is not a usable stream rate. Keep later points on the same grid.
		if ( ! minimum )
		{
			minimum = MAX( 1U, resolution );

			if ( minimum > maximum )
			{
				continue;
			}
		}

		range.Minimum = minimum;
		range.Maximum = maximum;
		range.Resolution = resolution;

		if ( Audio_ClockScaleRange( unit, &range ) )
		{
			StoreClockRange( unit, &range );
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
AddClockRate( struct AudioUnit *unit, struct AudioEndpoint *endpoint, U32 rate )
{
	U32 index;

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
Audio_ClockEndpointRates( struct AudioUnit *unit, struct AudioEndpoint *endpoint )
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

	endpoint->Rates[0] = unit->Format.SampleRate;
	endpoint->RateCount = 1;

	for( index = 0; index < unit->ClockRangeCount; index++ )
	{
		range = & unit->ClockRanges[index];

		AddClockRate( unit, endpoint, range->Minimum );

		if ( range->Resolution )
		{
			count = ( range->Maximum - range->Minimum ) / range->Resolution;

			if ( count < AUDIO_ENDPOINT_MAX_RATES )
			{
				for( item = 1; item <= count; item++ )
				{
					AddClockRate( unit, endpoint, range->Minimum + item * range->Resolution );
				}
			}
			else
			{
				AddClockRate( unit, endpoint, range->Minimum + count * range->Resolution );
			}
		}
	}

	for( index = 0; index < sizeof( common ) / sizeof( common[0] ); index++ )
	{
		AddClockRate( unit, endpoint, common[index] );
	}
}

// --

static S32
ProgramClockSource( struct AudioUnit *unit, U32 source_rate, const struct IOStdReq *ioreq )
{
	struct AudioUAC4Address address;

	U8 data[4];

	if ( ( ! unit->Clock.Writable ) || ( ! Audio_ClockGuard( unit, &unit->Clock, FALSE, TRUE ) ) )
	{
		return ( FALSE );
	}

	data[0] = source_rate;
	data[1] = source_rate >> 8;
	data[2] = source_rate >> 16;
	data[3] = source_rate >> 24;

	if ( unit->Protocol == AUDIO_PROTOCOL_UAC4 )
	{
		address.Interface = unit->Clock.Interface;
		address.Entity = unit->Clock.Entity;
		address.Selector = 1;
		address.Channel = 0;
		address.Pin = 0;

		return ( Audio_UAC4SetControl( unit, &address, unit->Clock.SourceCaps, data, sizeof( data ), ioreq ) );
	}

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

	return ( ( ProgramClockSource( unit, source_rate, NULL ) ) &&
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
Audio_ValidAlternate( struct AudioUnit *unit )
{
	U8 data[33];
	U32 actual;
	U32 byte;

	if ( ! ( unit->StreamControls & 4 ) )
	{
		return ( TRUE );
	}

	actual = Audio_EntityControl( unit, unit->InterfaceNr, 0, 0x0200, 1, TRUE, data, sizeof( data ) );

	byte = unit->AltNr / 8 + 1;

	return ( ( actual > byte ) && ( actual == data[0] + 1U ) && ( data[1] & 1 ) &&
		( data[byte] & ( 1U << ( unit->AltNr % 8 ) ) ) );
}

// --

SEC_CODE S32
Audio_ClockSourceReady( struct AudioUnit *unit )
{
	return ( ( Audio_ClockUsable( unit, &unit->Clock ) ) && ( Audio_ClockRate( unit ) == unit->Format.SampleRate ) );
}

// --

SEC_CODE S32
Audio_ClockStreamReady( struct AudioUnit *unit )
{
	U8 value;

	if ( ! AUDIO_CLOCK_ENTITIES( unit ) )
	{
		return ( unit->RateValid );
	}

	if ( ( unit->StreamControls & 1 ) &&
		( ( Audio_EntityControl( unit, unit->InterfaceNr, 0, 0x0100, 1, TRUE, &value, 1 ) != 1 ) ||
		  ( value != unit->AltNr ) ) )
	{
		return ( FALSE );
	}

	return ( Audio_ClockSourceReady( unit ) );
}

// --

SEC_CODE S32
Audio_ClockSetRate( struct AudioUnit *unit, U32 rate, const struct IOStdReq *ioreq )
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
			return ( Audio_ClockUsable( unit, &unit->Clock ) );
		}
	}

	if ( ! Audio_ClockGuard( unit, &unit->Clock, FALSE, FALSE ) )
	{
		return ( FALSE );
	}

	if ( ( was_active ) && ( ! USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, 0 ) ) )
	{
		return ( FALSE );
	}

	unit->ActiveAlt = FALSE;

	attempted = ClockPathMatches( unit );

	written = ( attempted ) && ( ProgramClockSource( unit, source_rate, ioreq ) );

	if ( ( written ) && ( Audio_ValidAlternate( unit ) ) )
	{
		unit->ActiveAlt = USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, unit->AltNr ) != 0;
	}

	if ( ( written ) && ( unit->ActiveAlt ) && ( Audio_ClockRate( unit ) == rate ) && ( Audio_ClockUsable( unit, &unit->Clock ) ) )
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
