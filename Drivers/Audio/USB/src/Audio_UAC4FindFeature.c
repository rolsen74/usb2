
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
#define UAC4_SELECTOR_UNIT 6
#define UAC4_FEATURE_UNIT 7
#define UAC4_EFFECT_UNIT 8
#define UAC4_PROCESSING_UNIT 9
#define UAC4_EXTENSION_UNIT 10
#define UAC4_RATE_CONVERTER 13
#define UAC4_FEATURE_ENTITY_LIMIT 256

struct FeatureEntity
{
	U16 ID;
	U16 Source;
	U16 Type;
	U8 HasControl;
	U8 Streaming;
	U8 Interface;
	U8 Dynamic;
	U8 ChangesChannels;
};

struct FeatureRoute
{
	U16 Input;
	U16 Feature;
	U8 Ambiguous;
	U8 UsesFeature;
	U8 Dynamic;
	U8 ChangesChannels;
};

// --

static U16
Word( const U8 *data )
{
	return ( data[0] | ( (U16) data[1] << 8 ) );
}

// --

static S32
IsControlList( const U8 *list )
{
	return ( ( ( list[1] == 0x21 ) || ( list[1] == 0x24 ) ) &&
		( ( list[0] < 3 ) || ( list[2] == 1 ) ) );
}

// --

static const struct FeatureEntity *
FindEntity( const struct FeatureEntity *entities, U32 count, U16 id )
{
	U32 index;

	for( index = 0; index < count; index++ )
	{
		if ( entities[index].ID == id )
		{
			return ( &entities[index] );
		}
	}

	return ( NULL );
}

// --

static S32
ReadEntity( struct AudioUnit *unit, const U8 *data, struct FeatureEntity *entity,
	const struct AudioUAC4Feature *feature )
{
	U32 size;
	U32 offset;
	U32 count;
	U32 variant;
	U32 pin;
	U8 selected[3];

	size = Word( data );
	entity->Type = Word( data + 4 );
	entity->ID = 0;
	entity->Source = 0;
	entity->HasControl = FALSE;
	entity->Streaming = FALSE;
	entity->Interface = 0;
	entity->Dynamic = FALSE;
	entity->ChangesChannels = FALSE;

	// Non-signal descriptors cannot be addressed as a Feature Unit.
	if ( ( entity->Type < UAC4_INPUT_TERMINAL ) || ( entity->Type == 4 ) ||
		( entity->Type > UAC4_RATE_CONVERTER ) )
	{
		return ( TRUE );
	}

	if ( ( size < 12 ) || ( ! Word( data + 10 ) ) )
	{
		return ( FALSE );
	}

	entity->ID = Word( data + 10 );

	switch( entity->Type )
	{
		case UAC4_INPUT_TERMINAL:
		case UAC4_OUTPUT_TERMINAL:
		{
			offset = 22;

			if ( entity->Type == UAC4_INPUT_TERMINAL )
			{
				if ( size < 26 )
				{
					return ( FALSE );
				}

				count = Word( data + 20 );

				if ( ! count )
				{
					return ( FALSE );
				}

				offset = 24U + 2U * count;
			}

			if ( size < offset + 2 )
			{
				return ( FALSE );
			}

			variant = Word( data + offset );

			if ( ( variant > 2 ) || ( ( ! variant ) && ( size != offset + 2 ) ) ||
				( ( variant == 1 ) && ( size != offset + 3 ) ) ||
				( ( variant == 2 ) && ( ( size < offset + 4 ) ||
				  ( size != offset + 4U + 2U * Word( data + offset + 2 ) ) ) ) )
			{
				return ( FALSE );
			}

			if ( variant == 1 )
			{
				entity->Streaming = TRUE;
				entity->Interface = data[offset + 2];
			}

			if ( entity->Type == UAC4_OUTPUT_TERMINAL )
			{
				entity->Source = Word( data + 12 );
			}

			break;
		}

		case UAC4_FEATURE_UNIT:
		{
			if ( ( size < 18 ) || ( ( size - 18 ) % 4 ) )
			{
				return ( FALSE );
			}

			offset = 14U + 4U * feature->Channel;
			entity->Source = Word( data + 12 );
			entity->HasControl = ( size >= offset + 4 ) && ( data[offset] & ( 1U << ( feature->Selector - 1 ) ) );
			break;
		}

		case UAC4_EFFECT_UNIT:
		case UAC4_RATE_CONVERTER:
		{
			offset = entity->Type == UAC4_EFFECT_UNIT ? 14 : 12;

			if ( size < ( entity->Type == UAC4_EFFECT_UNIT ? 20 : 22 ) )
			{
				return ( FALSE );
			}

			entity->Source = Word( data + offset );
			break;
		}

		case UAC4_MIXER_UNIT:
		case UAC4_SELECTOR_UNIT:
		case UAC4_PROCESSING_UNIT:
		case UAC4_EXTENSION_UNIT:
		{
			offset = entity->Type == UAC4_MIXER_UNIT ? 18 : entity->Type == UAC4_SELECTOR_UNIT ? 16 :
				entity->Type == UAC4_PROCESSING_UNIT ? 20 : 34;

			if ( size < offset + 2 )
			{
				return ( FALSE );
			}

			count = Word( data + offset );

			if ( ( ! count ) || ( size < offset + 2U + 2U * count ) )
			{
				return ( FALSE );
			}

			entity->ChangesChannels = entity->Type != UAC4_SELECTOR_UNIT;
			entity->Dynamic = count > 1;
			pin = 1;

			if ( ( entity->Dynamic ) && ( entity->Type == UAC4_SELECTOR_UNIT ) )
			{
				if ( Audio_UAC4Command( unit, feature->Interface, entity->ID, 1, 1, TRUE, selected, sizeof( selected ) ) != 2 )
				{
					return ( FALSE );
				}

				pin = Word( selected );

				if ( ( ! pin ) || ( pin > count ) )
				{
					return ( FALSE );
				}
			}
			else if ( count > 1 )
			{
				// A mixer or processor can combine inputs. This is not a single path.
				break;
			}

			entity->Source = Word( data + offset + 2U * pin );
			break;
		}
	}

	return ( TRUE );
}

// --

static void
TraceRoute( const struct FeatureEntity *entities, U32 count, U16 source, U16 tracked, struct FeatureRoute *route )
{
	const struct FeatureEntity *entity;

	U32 hop;

	route->Input = 0;
	route->Feature = 0;
	route->Ambiguous = FALSE;
	route->UsesFeature = FALSE;
	route->Dynamic = FALSE;
	route->ChangesChannels = FALSE;

	// An acyclic path cannot visit more entities than the graph contains.
	for( hop = 0; ( hop < count ) && ( source ); hop++ )
	{
		entity = FindEntity( entities, count, source );

		if ( ! entity )
		{
			break;
		}

		route->Dynamic |= entity->Dynamic;
		route->ChangesChannels |= entity->ChangesChannels;

		if ( entity->Type == UAC4_INPUT_TERMINAL )
		{
			route->Input = source;

			return;
		}

		if ( entity->Type == UAC4_FEATURE_UNIT )
		{
			route->UsesFeature |= source == tracked;

			if ( entity->HasControl )
			{
				route->Ambiguous |= route->Feature != 0;
				route->Feature = source;
			}
		}

		source = entity->Source;
	}
}

// --

static U16
SelectFeature( const struct AudioUnit *unit, const struct FeatureEntity *entities, U32 count, U16 channel )
{
	struct FeatureRoute route;
	const struct FeatureEntity *input;

	U32 index;
	U16 chosen;
	S32 capture;
	S32 matched;

	chosen = 0;
	matched = FALSE;
	capture = !! ( unit->EndPoint & EPADR_Dir_Mask );

	for( index = 0; index < count; index++ )
	{
		if ( ( entities[index].Type != UAC4_OUTPUT_TERMINAL ) ||
			( capture ? ( ( entities[index].ID != unit->TerminalLink ) || ( ! entities[index].Streaming ) ||
				( entities[index].Interface != unit->InterfaceNr ) ) : entities[index].Streaming ) )
		{
			continue;
		}

		TraceRoute( entities, count, entities[index].Source, 0, &route );

		if ( ( ! route.Input ) || ( ( ! capture ) && ( route.Input != unit->TerminalLink ) ) )
		{
			continue;
		}

		input = FindEntity( entities, count, route.Input );

		if ( ( capture ? input->Streaming : ( ( ! input->Streaming ) || ( input->Interface != unit->InterfaceNr ) ) ) ||
			( route.Ambiguous ) || ( ( channel ) && ( route.ChangesChannels ) ) ||
			( ( matched ) && ( chosen != route.Feature ) ) )
		{
			return ( 0 );
		}

		chosen = route.Feature;
		matched = TRUE;
	}

	return ( chosen );
}

// --

static S32
FeatureExclusive( const struct AudioUnit *unit, const struct FeatureEntity *entities, U32 count, U16 feature )
{
	struct FeatureRoute route;

	U32 index;
	U32 consumers;
	S32 capture;

	consumers = 0;
	capture = !! ( unit->EndPoint & EPADR_Dir_Mask );

	for( index = 0; index < count; index++ )
	{
		if ( entities[index].Type != UAC4_OUTPUT_TERMINAL )
		{
			continue;
		}

		TraceRoute( entities, count, entities[index].Source, feature, &route );

		// An unresolved route could also use the Feature Unit. Allow reads only.
		if ( ( ! route.Input ) || ( route.Dynamic ) || ( ( route.UsesFeature ) && ( capture ?
			( entities[index].ID != unit->TerminalLink ) :
			( ( route.Input != unit->TerminalLink ) || ( entities[index].Streaming ) ) ) ) )
		{
			return ( FALSE );
		}

		if ( route.UsesFeature )
		{
			consumers++;
		}
	}

	return ( consumers == 1 );
}

// --

SEC_CODE S32
Audio_UAC4FindFeature( struct AudioUnit *unit, struct AudioUAC4Feature *feature, const struct IOStdReq *ioreq )
{
	struct FeatureEntity *entities;
	const U8 *control;
	const U8 *limit;
	const U8 *list;
	U8 *data;

	U32 size;
	U32 streams;
	U32 capacity;
	U32 index;
	U32 count;
	U16 chosen;
	S32 valid;

	if ( USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_ConfigSize,
		&size, sizeof( size ) ) != sizeof( size ) )
	{
		return ( FALSE );
	}

	control = Audio_ControlInterface( unit, size, &streams );

	if ( ! control )
	{
		return ( FALSE );
	}

	limit = (const U8 *) unit->StartMsg->ConfigDescriptors + size;
	capacity = 0;

	for( list = control + control[0]; ( list < limit ) && ( list[1] != DSCTYPE_Interface ); list += list[0] )
	{
		if ( IsControlList( list ) )
		{
			if ( ( list[0] < 6 ) || ( list[0] != 4U + 2U * list[3] ) )
			{
				return ( FALSE );
			}

			capacity += list[3];
		}
	}

	if ( ( ! capacity ) || ( capacity > UAC4_FEATURE_ENTITY_LIMIT ) )
	{
		return ( FALSE );
	}

	entities = AllocVecTags( capacity * sizeof( *entities ), TAG_END );

	if ( ! entities )
	{
		return ( FALSE );
	}

	count = 0;
	chosen = 0;
	feature->Interface = control[2];
	feature->Writable = FALSE;

	for( list = control + control[0]; ( list < limit ) && ( list[1] != DSCTYPE_Interface ); list += list[0] )
	{
		if ( ! IsControlList( list ) )
		{
			continue;
		}

		for( index = 0; index < list[3]; index++ )
		{
			if ( ioreq->io_Flags & AUDIO_IO_ABORT )
			{
				goto done;
			}

			data = Audio_UAC4Descriptor( unit, control[2], Word( list + 4 + 2U * index ) );

			if ( ! data )
			{
				goto done;
			}

			valid = ReadEntity( unit, data, &entities[count], feature );

			FreeVec( data );

			if ( ! valid )
			{
				goto done;
			}

			if ( entities[count].ID )
			{
				if ( FindEntity( entities, count, entities[count].ID ) )
				{
					goto done;
				}

				count++;
			}
		}
	}

	chosen = SelectFeature( unit, entities, count, feature->Channel );

	if ( chosen )
	{
		feature->Entity = chosen;
		feature->Writable = FeatureExclusive( unit, entities, count, chosen );
	}

done:
	FreeVec( entities );

	return ( chosen != 0 );
}

// --
