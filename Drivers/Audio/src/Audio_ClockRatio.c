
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
ReadClockFactor( struct AudioUnit *unit, U8 interface, U8 entity, U16 selector )
{
	U8 data[2];

	if ( Audio_EntityControl( unit, interface, entity, selector, 1, TRUE, data, sizeof( data ) ) != sizeof( data ) )
	{
		return ( 0 );
	}

	return ( data[0] | ( (U32) data[1] << 8 ) );
}

// --

static U32
ClockGCD( U32 a, U32 b )
{
	U32 remainder;

	while( b )
	{
		remainder = a % b;
		a = b;
		b = remainder;
	}

	return ( a );
}

// --

SEC_CODE S32
Audio_ClockRatio( struct AudioUnit *unit, U8 interface, const U8 *entities, U32 count, struct AudioClockPath *clock_path )
{
	U32 numerators[AUDIO_CLOCK_PATH_LIMIT];
	U32 denominators[AUDIO_CLOCK_PATH_LIMIT];
	U32 divisor;
	U32 numerator;
	U32 denominator;
	U32 index;
	U32 item;

	numerator = 1;
	denominator = 1;

	for( index = 0; index < count; index++ )
	{
		numerators[index] = ReadClockFactor( unit, interface, entities[index], 0x0100 );

		if ( ! numerators[index] )
		{
			return ( FALSE );
		}

		denominators[index] = ReadClockFactor( unit, interface, entities[index], 0x0200 );

		if ( ! denominators[index] )
		{
			return ( FALSE );
		}
	}

	// Cancel across the entire chain before multiplying the remaining factors.
	for( index = 0; index < count; index++ )
	{
		for( item = 0; ( item < count ) && ( denominators[index] > 1 ); item++ )
		{
			divisor = ClockGCD( denominators[index], numerators[item] );

			numerators[item] /= divisor;
			denominators[index] /= divisor;
		}
	}

	for( index = 0; index < count; index++ )
	{
		// A larger reduced factor cannot map two nonzero 32-bit rates.
		if ( ( numerator > 0xffffffffU / numerators[index] ) ||
			( denominator > 0xffffffffU / denominators[index] ) )
		{
			return ( FALSE );
		}

		numerator *= numerators[index];
		denominator *= denominators[index];
	}

	clock_path->Numerator = numerator;
	clock_path->Denominator = denominator;

	return ( TRUE );
}

// --

SEC_CODE S32
Audio_ClockScaleRate( U32 rate, U32 numerator, U32 denominator, U32 *result )
{
	U64 scaled;

	if ( ( ! denominator ) || ( ! numerator ) )
	{
		return ( FALSE );
	}

	if ( numerator == denominator )
	{
		*result = rate;

		return ( TRUE );
	}

	scaled = (U64) rate * numerator;

	if ( ( scaled % denominator ) || ( scaled / denominator > 0xffffffffU ) )
	{
		return ( FALSE );
	}

	*result = scaled / denominator;

	return ( TRUE );
}

// --

// Modular inverse for coprime values. Modulus one represents no constraint.
static U32
ClockInverse( U32 value, U32 modulus )
{
	S64 previous;
	S64 next;
	S64 coefficient;
	U32 divisor;
	U32 remainder;
	U32 quotient;

	previous = 0;
	coefficient = 1;
	divisor = modulus;

	while( value )
	{
		quotient = divisor / value;
		remainder = divisor % value;
		next = previous - (S64) quotient * coefficient;
		divisor = value;
		value = remainder;
		previous = coefficient;
		coefficient = next;
	}

	if ( previous < 0 )
	{
		previous += modulus;
	}

	return ( previous );
}

// --

SEC_CODE S32
Audio_ClockScaleRange( struct AudioUnit *unit, struct AudioClockRange *range )
{
	U64 first;
	U64 last;
	U64 limit;
	U64 stride;
	U32 numerator;
	U32 denominator;
	U32 divisor;
	U32 modulus;
	U32 inverse;
	U32 offset;

	numerator = unit->Clock.Numerator;
	denominator = unit->Clock.Denominator;

	if ( ( ! numerator ) || ( ! denominator ) )
	{
		return ( FALSE );
	}

	if ( numerator == denominator )
	{
		return ( TRUE );
	}

	if ( range->Minimum == range->Maximum )
	{
		if ( ! Audio_ClockScaleRate( range->Minimum, numerator, denominator, &range->Minimum ) )
		{
			return ( FALSE );
		}

		range->Maximum = range->Minimum;
		range->Resolution = 0;

		return ( TRUE );
	}

	// Keep points on the source's rate grid which are divisible by the denominator.
	divisor = ClockGCD( range->Resolution, denominator );

	if ( range->Minimum % divisor )
	{
		return ( FALSE );
	}

	modulus = denominator / divisor;

	inverse = ClockInverse( ( range->Resolution / divisor ) % modulus, modulus );

	offset = (U64) ( modulus - ( range->Minimum / divisor ) % modulus ) * inverse % modulus;
	first = (U64) range->Minimum + (U64) offset * range->Resolution;
	limit = (U64) 0xffffffffU * denominator / numerator;
	limit = MIN( limit, range->Maximum );

	if ( first > limit )
	{
		return ( FALSE );
	}

	stride = (U64) range->Resolution * modulus;
	last = first + ( limit - first ) / stride * stride;
	range->Minimum = first / denominator * numerator;
	range->Maximum = last / denominator * numerator;
	range->Resolution = last == first ? 0 : stride / denominator * numerator;

	return ( TRUE );
}

// --
