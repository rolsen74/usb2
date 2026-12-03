
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define UAC4_INPUT_TERMINAL 2
#define UAC4_OUTPUT_TERMINAL 3
#define UAC4_MIXER_UNIT 5
#define UAC4_SIGNAL_SELECTOR 6
#define UAC4_FEATURE_UNIT 7
#define UAC4_EFFECT_UNIT 8
#define UAC4_PROCESSING_UNIT 9
#define UAC4_EXTENSION_UNIT 10
#define UAC4_CLOCK_SOURCE 11
#define UAC4_CLOCK_SELECTOR 12
#define UAC4_RATE_CONVERTER 13
#define UAC4_CLUSTER 14
#define UAC4_POWER_DOMAIN 16
#define UAC4_AS_SELF 0x101
#define UAC4_AS_FREQUENCY 0x102

static U16
Word( const U8 *data )
{
	return ( data[0] | ( (U16) data[1] << 8 ) );
}

// --

static U32
LongWord( const U8 *data )
{
	return ( Word( data ) | ( (U32) Word( data + 2 ) << 16 ) );
}

// --

static U8 *
FindEntity( struct AudioUnit *unit, const U8 *control, const U8 *limit, U16 entity, U16 terminalType )
{
	const U8 *list;
	U8 *data;

	U32 index;
	U32 offset;
	U16 subtype;
	U16 size;
	U16 clusters;

	for( list = control + control[0]; ( list < limit ) && ( list[1] != DSCTYPE_Interface ); list += list[0] )
	{
		if ( ( list[0] < 4 ) || ( ( list[1] != 0x21 ) && ( list[1] != 0x24 ) ) || ( list[2] != 1 ) ||
			( list[0] != 4U + 2U * list[3] ) )
		{
			continue;
		}

		for( index = 0; index < list[3]; index++ )
		{
			data = Audio_UAC4Descriptor( unit, control[2], Word( list + 4 + 2 * index ) );

			if ( ! data )
			{
				continue;
			}

			size = Word( data );
			subtype = Word( data + 4 );

			if ( ( size >= 12 ) && ( subtype >= UAC4_INPUT_TERMINAL ) &&
				( subtype <= UAC4_RATE_CONVERTER ) && ( subtype != 4 ) )
			{
				if ( ( entity ) && ( Word( data + 10 ) == entity ) )
				{
					return ( data );
				}

				if ( subtype == terminalType )
				{
					offset = 22;

					if ( subtype == UAC4_INPUT_TERMINAL )
					{
						clusters = ( size >= 22 ) ? Word( data + 20 ) : 0;
						offset = 24U + 2U * clusters;
					}

					if ( ( size > offset + 2 ) && ( Word( data + offset ) == 1 ) &&
						( data[offset + 2] == unit->InterfaceNr ) && ( Word( data + 10 ) ) )
					{
						return ( data );
					}
				}
			}

			FreeVec( data );
		}
	}

	return ( NULL );
}

// --

static S32
WakeEntity( struct AudioUnit *unit, const U8 *control, const U8 *limit, U16 entity )
{
	const U8 *list;
	U8 *data;

	U32 index;
	U32 member;
	U8 delays[8];
	S32 ready;

	for( list = control + control[0]; ( list < limit ) && ( list[1] != DSCTYPE_Interface ); list += list[0] )
	{
		if ( ( list[0] < 4 ) || ( ( list[1] != 0x21 ) && ( list[1] != 0x24 ) ) || ( list[2] != 1 ) ||
			( list[0] != 4U + 2U * list[3] ) )
		{
			continue;
		}

		for( index = 0; index < list[3]; index++ )
		{
			data = Audio_UAC4Descriptor( unit, control[2], Word( list + 4 + 2 * index ) );

			if ( ! data )
			{
				continue;
			}

			if ( ( Word( data ) >= 34 ) && ( Word( data + 4 ) == UAC4_POWER_DOMAIN ) &&
				( 34U + 2U * Word( data + 32 ) == Word( data ) ) )
			{
				for( member = 0; member < Word( data + 32 ); member++ )
				{
					if ( Word( data + 34 + 2 * member ) == entity )
					{
						delays[0] = data[18];
						delays[1] = data[19];
						delays[2] = data[22];
						delays[3] = data[23];
						delays[4] = data[26];
						delays[5] = data[27];
						delays[6] = data[30];
						delays[7] = data[31];

						ready = Audio_WakeDomain( unit, control[2], Word( data + 10 ), 0x0100, delays, 4 );

						FreeVec( data );

						return ( ready );
					}
				}
			}

			FreeVec( data );
		}
	}

	return ( TRUE );
}

// --

static U16
SelectedInput( struct AudioUnit *unit, U8 interface, U16 id, const U8 *data, U16 *pin, U16 *pins )
{
	U8 value[2];

	if ( Word( data ) < 18 )
	{
		return ( 0 );
	}

	*pins = Word( data + 16 );

	if ( ( 18U + 2U * *pins > Word( data ) ) ||
		( Audio_UAC4Command( unit, interface, id, 1, 1, TRUE, value, sizeof( value ) ) != sizeof( value ) ) )
	{
		return ( 0 );
	}

	*pin = Word( value );

	if ( ( ! *pin ) || ( *pin > *pins ) )
	{
		return ( 0 );
	}

	return ( Word( data + 16 + 2U * *pin ) );
}

// --

static S32
UnitOutputCluster( struct AudioUnit *unit, U8 interface, U16 entity, const U8 *data, U16 type,
	U16 *cluster, U16 *next )
{
	U32 size;
	U32 offset;
	U16 pins;
	U16 count;
	U16 index;
	U16 controlOffset;
	U16 pinsOffset;
	U8 controlMask;
	U8 value[2];

	size = Word( data );
	pinsOffset = 18;
	controlOffset = 12;
	controlMask = 1;

	if ( type == UAC4_PROCESSING_UNIT )
	{
		pinsOffset = 20;
		controlOffset = 14;

		if ( size < 24 )
		{
			return ( FALSE );
		}

		controlMask = Word( data + 12 ) == 4 ? 1 : 2;
	}
	else if ( type == UAC4_EXTENSION_UNIT )
	{
		pinsOffset = 34;
		controlOffset = 28;
	}

	if ( size < pinsOffset + 6U )
	{
		return ( FALSE );
	}

	pins = Word( data + pinsOffset );
	offset = pinsOffset + 2U + 2U * pins;

	if ( ( ! pins ) || ( size < offset + 2 ) )
	{
		return ( FALSE );
	}

	count = Word( data + offset );

	if ( ( ! count ) || ( size != offset + 2U + 2U * count ) )
	{
		return ( FALSE );
	}

	index = 1;

	if ( data[controlOffset] & controlMask )
	{
		if ( Audio_UAC4Command( unit, interface, entity, 2, 1, TRUE, value, sizeof( value ) ) != 1 )
		{
			return ( FALSE );
		}

		index = value[0];
	}
	else if ( count != 1 )
	{
		return ( FALSE );
	}

	if ( index > count )
	{
		return ( FALSE );
	}

	*cluster = index ? Word( data + offset + 2U * index ) : 0;
	*next = *cluster ? 0 : Word( data + pinsOffset + 2 );

	return ( TRUE );
}

// --

static U16
CaptureCluster( struct AudioUnit *unit, const U8 *control, const U8 *limit, U16 source )
{
	U8 *data;

	U16 visited[256];
	U32 hop;
	U32 index;
	U16 type;
	U16 next;
	U16 pin;
	U16 pins;
	U16 count;
	U16 cluster;
	U8 value[2];

	for( hop = 0; ( hop < sizeof( visited ) / sizeof( visited[0] ) ) && ( source ); hop++ )
	{
		for( index = 0; index < hop; index++ )
		{
			if ( visited[index] == source )
			{
				return ( 0 );
			}
		}

		visited[hop] = source;

		data = FindEntity( unit, control, limit, source, 0 );

		if ( ! data )
		{
			break;
		}

		type = Word( data + 4 );
		next = 0;
		cluster = 0;

		if ( ( type == UAC4_INPUT_TERMINAL ) && ( Word( data ) >= 24 ) )
		{
			count = Word( data + 20 );
			pin = 1;

			if ( ( data[14] & 1 ) &&
				( Audio_UAC4Command( unit, control[2], source, 1, 1, TRUE, value, sizeof( value ) ) == 1 ) )
			{
				pin = value[0];
			}
			else if ( data[14] & 1 )
			{
				pin = 0;
			}

			if ( ( pin ) && ( pin <= count ) && ( 26U + 2U * count <= Word( data ) ) )
			{
				cluster = Word( data + 20 + 2U * pin );
			}
		}
		else if ( ( Word( data ) >= ( type == UAC4_EFFECT_UNIT ? 16 : 14 ) ) &&
			( ( type == UAC4_FEATURE_UNIT ) || ( type == UAC4_RATE_CONVERTER ) || ( type == UAC4_EFFECT_UNIT ) ) )
		{
			next = Word( data + ( type == UAC4_EFFECT_UNIT ? 14 : 12 ) );
		}
		else if ( type == UAC4_SIGNAL_SELECTOR )
		{
			next = SelectedInput( unit, control[2], source, data, &pin, &pins );
		}
		else if ( ( type == UAC4_MIXER_UNIT ) || ( type == UAC4_PROCESSING_UNIT ) || ( type == UAC4_EXTENSION_UNIT ) )
		{
			UnitOutputCluster( unit, control[2], source, data, type, &cluster, &next );
		}

		FreeVec( data );

		if ( cluster )
		{
			return ( cluster );
		}

		source = next;
	}

	return ( 0 );
}

// --

static U32
ClusterPositions( const U8 *data, U16 channels )
{
	// PositionMask uses the standard UAC channel bitmap and its channel order.
	static const U8 positions[] =
	{
		1, 2, 3, 7, 8, 0, 0, 10, 11, 0, 0, 5, 6, 9, 0, 0, 0, 0,
		12, 13, 15, 14
	};
	const U8 *segment;
	const U8 *end;

	U32 mask;
	U32 current;
	U32 previous;
	U16 size;
	U16 type;
	U16 relationship;
	U16 found;
	U8 position;

	segment = data + 12;
	end = data + Word( data );
	mask = 0;
	current = 0;
	previous = 0;
	found = 0;

	while( end - segment >= 4 )
	{
		size = Word( segment );
		type = Word( segment + 2 );

		if ( ( size < 4 ) || ( size > end - segment ) )
		{
			return ( 0 );
		}

		if ( type == 0x0101 )
		{
			if ( ( size < 10 ) || ( current ) )
			{
				return ( 0 );
			}

			relationship = Word( segment + 6 );
			position = 0;

			if ( ( relationship >= 0x8001 ) && ( relationship - 0x8001U < sizeof( positions ) ) )
			{
				position = positions[relationship - 0x8001];
			}
			else if ( relationship == 0x8039 )
			{
				position = 4;
			}

			current = position;
		}
		else if ( ( type == 0xffff ) && ( current ) )
		{
			if ( current <= previous )
			{
				return ( 0 );
			}

			mask |= 1U << ( current - 1 );
			previous = current;
			current = 0;
			found++;
		}

		segment += size;
	}

	return ( segment == end && found == channels ? mask : 0 );
}

// --

SEC_CODE S32
Audio_UAC4Format( struct AudioUnit *unit, U32 size, const U8 *descriptors, const U8 *end,
	U8 alt, U8 endpoint, struct AudioUAC4Format *format )
{
	const U8 *control;
	const U8 *config_end;
	const U8 *list;
	U8 *data;

	U32 streams;
	U32 index;
	U32 ordinal;
	U16 cluster;
	U16 channels;
	U16 type;
	U16 mode;
	U16 bytes;
	U16 bits;
	S32 found;

	control = Audio_ControlInterface( unit, size, &streams );

	if ( ! control )
	{
		return ( FALSE );
	}

	config_end = (const U8 *) unit->StartMsg->ConfigDescriptors + size;
	found = FALSE;
	format->RateCount = 0;

	for( list = descriptors; list < end; list += list[0] )
	{
		if ( ( list[0] < 4 ) || ( ( list[1] != 0x21 ) && ( list[1] != 0x24 ) ) || ( list[2] != 2 ) ||
			( list[0] != 4U + 2U * list[3] ) )
		{
			continue;
		}

		for( index = 0; index < list[3]; index++ )
		{
			data = Audio_UAC4Descriptor( unit, control[2], Word( list + 4 + 2 * index ) );

			if ( ! data )
			{
				return ( FALSE );
			}

			type = Word( data + 4 );

			if ( ( type == UAC4_AS_FREQUENCY ) && ( Word( data ) == 18 ) &&
				( format->RateCount < AUDIO_CLOCK_RANGE_LIMIT ) )
			{
				format->Rates[format->RateCount].Minimum = LongWord( data + 10 );
				format->Rates[format->RateCount].Maximum = LongWord( data + 14 );
				format->RateCount++;
			}
			else if ( type == UAC4_AS_FREQUENCY )
			{
				FreeVec( data );

				return ( FALSE );
			}

			if ( type == UAC4_AS_SELF )
			{
				if ( ( found ) || ( Word( data ) != 28 ) )
				{
					FreeVec( data );

					return ( FALSE );
				}

				mode = Word( data + 18 );
				bytes = Word( data + 20 );
				bits = Word( data + 22 );
				if ( ( ( mode > 5 ) && ( mode < 0x0100 || mode > 0x0119 ) ) ||
					( bytes > 8 ) || ( bits > 64 ) || ( Word( data + 24 ) & ~1U ) ||
					( ( mode >= 0x0100 ) && ( Word( data + 26 ) ) ) )
				{
					FreeVec( data );

					return ( FALSE );
				}

				found = TRUE;
				format->PCM = mode >= 0x0100 ? 7 : mode + 1;
				format->FormatCode = mode;
				format->ControlBytes = Word( data + 26 );
				format->AuxiliaryProtocols = Word( data + 24 );
				format->Bytes = bytes;
				format->Bits = bits;
				// Normalize the opt-control bits to the common AS representation.
				format->Controls = ( data[10] & 1 ) | ( ( data[10] & 2 ) << 1 );
				format->StartUnits = Word( data + 14 );
				format->StartDelay = Word( data + 16 );
			}

			FreeVec( data );
		}
	}

	if ( ! found )
	{
		return ( FALSE );
	}

	data = FindEntity( unit, control, config_end, 0, ( endpoint & EPADR_Dir_Mask ) ? UAC4_OUTPUT_TERMINAL : UAC4_INPUT_TERMINAL );

	if ( ! data )
	{
		return ( FALSE );
	}

	format->Terminal = Word( data + 10 );
	cluster = Word( data + 12 );

	if ( endpoint & EPADR_Dir_Mask )
	{
		FreeVec( data );

		cluster = CaptureCluster( unit, control, config_end, cluster );
	}
	else
	{
		// The Input Terminal cluster list is in alternate-setting ordinal order.
		ordinal = 0;

		for( list = (const U8 *) unit->StartMsg->ConfigDescriptors; list < descriptors; list += list[0] )
		{
			if ( ( list[0] >= 9 ) && ( list[1] == DSCTYPE_Interface ) &&
				( list[2] == unit->InterfaceNr ) && ( list[3] ) && ( list[3] <= alt ) )
			{
				ordinal++;
			}
		}

		cluster = 0;

		if ( ( ordinal ) && ( ordinal <= Word( data + 20 ) ) )
		{
			cluster = Word( data + 20 + 2 * ordinal );
		}

		FreeVec( data );
	}

	data = Audio_UAC4Descriptor( unit, control[2], cluster );

	if ( ! data )
	{
		return ( FALSE );
	}

	channels = ( ( Word( data ) >= 12 ) && ( Word( data + 4 ) == UAC4_CLUSTER ) ) ? Word( data + 10 ) : 0;
	format->PositionMask = 0;
	format->ClusterSignature = 0;

	if ( channels )
	{
		format->PositionMask = ClusterPositions( data, channels );

		for( index = 0; index < Word( data ); index++ )
		{
			format->ClusterSignature = ( format->ClusterSignature * 16777619U ) ^ data[index];
		}
	}

	FreeVec( data );

	if ( ( ! channels ) || ( channels > 255 ) )
	{
		return ( FALSE );
	}

	format->Channels = channels;

	return ( TRUE );
}

// --

SEC_CODE S32
Audio_UAC4Clock( struct AudioUnit *unit, U32 size, U16 terminal, struct AudioClockPath *clock )
{
	const U8 *control;
	const U8 *limit;
	U8 *data;

	U32 streams;
	U32 hop;
	U16 type;
	U16 entity;
	U16 next;
	U16 pin;
	U16 pins;
	U8 caps[2];

	control = Audio_ControlInterface( unit, size, &streams );

	if ( ( ! control ) || ( ! terminal ) )
	{
		return ( FALSE );
	}

	limit = (const U8 *) unit->StartMsg->ConfigDescriptors + size;

	data = FindEntity( unit, control, limit, terminal, 0 );

	if ( ! data )
	{
		return ( FALSE );
	}

	entity = 0;
	type = Word( data + 4 );

	if ( ( type == UAC4_INPUT_TERMINAL ) && ( Word( data ) >= 14 ) )
	{
		entity = Word( data + 12 );
	}
	else if ( ( type == UAC4_OUTPUT_TERMINAL ) && ( Word( data ) >= 16 ) )
	{
		entity = Word( data + 14 );
	}

	FreeVec( data );

	if ( ! WakeEntity( unit, control, limit, terminal ) )
	{
		return ( FALSE );
	}

	clock->Entity = 0;
	clock->Writable = FALSE;
	clock->Validity = FALSE;
	clock->RangeValues = FALSE;
	clock->HasSelector = FALSE;
	clock->Selector = 0;
	clock->SelectorPins = 0;
	clock->SelectorPin = 0;
	clock->SelectorCount = 0;
	clock->MultiplierCount = 0;
	clock->SelectorWritable = FALSE;
	clock->SourceCaps = 0;
	clock->SelectorCaps = 0;
	clock->Interface = control[2];
	clock->Numerator = 1;
	clock->Denominator = 1;

	for( hop = 0; ( hop < AUDIO_CLOCK_PATH_LIMIT ) && ( entity ); hop++ )
	{
		data = FindEntity( unit, control, limit, entity, 0 );

		if ( ! data )
		{
			break;
		}

		type = Word( data + 4 );

		FreeVec( data );

		if ( ! WakeEntity( unit, control, limit, entity ) )
		{
			break;
		}

		if ( type == UAC4_CLOCK_SOURCE )
		{
			if ( Audio_UAC4Command( unit, control[2], entity, 1, 4, TRUE, caps, sizeof( caps ) ) != 1 )
			{
				break;
			}

			clock->Entity = entity;
			clock->SourceCaps = caps[0];
			clock->Writable = !! ( caps[0] & ( AUDIO_UAC4_CAP_CUR | AUDIO_UAC4_CAP_NEXT ) );
			clock->Validity = TRUE;
			clock->RangeValues = !! ( caps[0] & 4 );

			return ( TRUE );
		}

		if ( type != UAC4_CLOCK_SELECTOR )
		{
			break;
		}

		data = FindEntity( unit, control, limit, entity, 0 );

		if ( ! data )
		{
			break;
		}

		next = SelectedInput( unit, control[2], entity, data, &pin, &pins );

		FreeVec( data );

		if ( next )
		{
			clock->Selectors[clock->SelectorCount] = entity;
			clock->SelectedPins[clock->SelectorCount++] = pin;
		}

		if ( ( next ) && ( ! clock->HasSelector ) )
		{
			if ( Audio_UAC4Command( unit, control[2], entity, 1, 4, TRUE, caps, sizeof( caps ) ) != 1 )
			{
				caps[0] = 0;
			}

			clock->HasSelector = TRUE;
			clock->Selector = entity;
			clock->SelectorPin = pin;
			clock->SelectorPins = pins;
			clock->SelectorCaps = caps[0];
			clock->SelectorWritable = !! ( caps[0] & ( AUDIO_UAC4_CAP_CUR | AUDIO_UAC4_CAP_NEXT ) );
		}

		entity = next;
	}

	return ( FALSE );
}

// --
