
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"
#include <string.h>

// --

#define MIDI_CS_GROUP_BLOCK 0x26
#define MIDI_GROUP_HEADER_SIZE 5U
#define MIDI_GROUP_BLOCK_SIZE 13U
#define MIDI_GROUP_BLOCK_MAX 255U

// --

static BOOL
GroupBlockMap( const U8 *data, U32 length, const U8 **blocks )
{
	const U8 *desc;
	U32 offset;

	for ( offset = MIDI_GROUP_HEADER_SIZE; offset < length; offset += MIDI_GROUP_BLOCK_SIZE )
	{
		desc = data + offset;

		if ( ( desc[0] != MIDI_GROUP_BLOCK_SIZE ) || ( desc[1] != MIDI_CS_GROUP_BLOCK ) ||
			( desc[2] != 2 ) || ( ! desc[3] ) || ( blocks[desc[3]] ) ||
			( desc[4] > 2 ) || ( desc[5] > 15 ) || ( ! desc[6] ) || ( desc[5] + desc[6] > 16 ) )
		{
			return ( FALSE );
		}

		blocks[desc[3]] = desc;
	}

	return ( TRUE );
}

// --

static BOOL
ValidateGroups( const struct MIDIGroupEndpoint *endpoints, const U8 **blocks, U8 address )
{
	const struct MIDIGroupEndpoint *endpoint;

	const U8 *block;
	U32 slot;
	U32 index;
	U32 groups;
	U32 mask;
	U8 expected_type;
	U8 directions[256];
	U8 id;

	memset( directions, 0, sizeof( directions ) );

	for ( slot = 0; slot < 32; slot++ )
	{
		endpoint = &endpoints[slot];
		expected_type = slot >= 16 ? 2 : 1;
		groups = 0;

		for ( index = 0; index < endpoint->Count; index++ )
		{
			id = endpoint->IDs[index];
			block = blocks[id];

			if ( ( ! block ) || ( ( block[4] ) && ( block[4] != expected_type ) ) ||
				( directions[id] & expected_type ) )
			{
				return ( FALSE );
			}

			mask = ( ( 1U << block[6] ) - 1 ) << block[5];

			if ( groups & mask )
			{
				return ( FALSE );
			}

			groups |= mask;
			directions[id] |= expected_type;
		}
	}

	if ( address )
	{
		return ( TRUE );
	}

	for ( slot = 0; slot < 32; slot++ )
	{
		endpoint = &endpoints[slot];

		for ( index = 0; index < endpoint->Count; index++ )
		{
			block = blocks[endpoint->IDs[index]];

			Printf( "USB %s 0x%02lx, block %lu, UMP groups %lu-%lu, default protocol 0x%02lx\n",
				slot >= 16 ? "IN" : "OUT", (U32) endpoint->Address, (U32) block[3], (U32) block[5],
				(U32) block[5] + block[6] - 1, (U32) block[8] );
		}
	}

	return ( TRUE );
}

// --

static BOOL
SharedBlock( const struct MIDIGroupEndpoint *out, const struct MIDIGroupEndpoint *in, const U8 **blocks )
{
	U32 first;
	U32 second;
	U8 id;

	for ( first = 0 ; first < out->Count ; first++ )
	{
		id = out->IDs[first];

		if ( blocks[id][4] )
		{
			continue;
		}

		for ( second = 0 ; second < in->Count ; second++ )
		{
			if ( in->IDs[second] == id )
			{
				return ( TRUE );
			}
		}
	}

	return ( FALSE );
}

// --

static U8
InspectGroups( struct USB2_Interface *ifc, struct USB2_Register *claimed, U8 alt, U8 address, U8 peer, U8 *peerType )
{
	struct MIDIGroupEndpoint endpoints[32];
	struct USB2_Register *reg;
	struct Message *message;

	const U8 *blocks[256];
	const U8 *setting;
	U8 header[MIDI_GROUP_HEADER_SIZE];
	U8 *config;
	U8 *data;
	U32 size;
	U32 length;
	U32 slot;
	U32 peerSlot;
	U16 value;
	U8 result;

	reg = claimed;
	data = NULL;
	result = 0;

	config = MIDI_LoadConfig( ifc, &size );

	if ( ! config )
	{
		goto bailout;
	}

	setting = MIDI_FindSettingAlt( config, size, ifc->IFC_Num, 2, alt );

	memset( endpoints, 0, sizeof( endpoints ) );

	if ( ( ! setting ) || ( setting[3] != alt ) || ( ! MIDI_EndpointGroups( setting, config + size, endpoints ) ) )
	{
		goto bailout;
	}

	slot = ( address & 15 ) + ( address & EPADR_Dir_In ? 16 : 0 );
	peerSlot = ( peer & 15 ) + 16;

	if ( ( ( address ) && ( endpoints[slot].Address != address ) ) ||
		( ( peer ) && ( endpoints[peerSlot].Address != peer ) ) )
	{
		goto bailout;
	}

	if ( ! reg )
	{
		reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &ifc->IFC_ID,
			USB2Tag_Reg_Title, "USB2MIDI groups", TAG_END );

		if ( ! reg )
		{
			goto bailout;
		}
	}

	value = ( MIDI_CS_GROUP_BLOCK << 8 ) | alt;

	if ( ( ! MIDI_ReadInterface( reg->Res_Control, ifc->IFC_Num, REQCODE_Get_Descriptor, value, header, sizeof( header ) ) ) ||
		( header[0] != sizeof( header ) ) || ( header[1] != MIDI_CS_GROUP_BLOCK ) || ( header[2] != 1 ) )
	{
		goto bailout;
	}

	length = header[3] | ( (U32) header[4] << 8 );

	if ( ( length <= sizeof( header ) ) ||
		( length > sizeof( header ) + MIDI_GROUP_BLOCK_MAX * MIDI_GROUP_BLOCK_SIZE ) ||
		( ( length - sizeof( header ) ) % MIDI_GROUP_BLOCK_SIZE ) )
	{
		goto bailout;
	}

	data = AllocVecTags( length, TAG_END );

	if ( ! data )
	{
		goto bailout;
	}

	memset( blocks, 0, sizeof( blocks ) );

	if ( ( MIDI_ReadInterface( reg->Res_Control, ifc->IFC_Num, REQCODE_Get_Descriptor, value, data, length ) ) &&
		( ! memcmp( header, data, sizeof( header ) ) ) && ( GroupBlockMap( data, length, blocks ) ) &&
		( ValidateGroups( endpoints, blocks, address ) ) )
	{
		if ( ( ! peer ) || ( SharedBlock( &endpoints[slot], &endpoints[peerSlot], blocks ) ) )
		{
			result = address ? endpoints[slot].Type : TRUE;

			if ( peerType )
			{
				*peerType = endpoints[peerSlot].Type;
			}
		}
	}

bailout:
	FreeVec( data );

	FreeVec( config );

	if ( ( reg ) && ( ! claimed ) )
	{
		while ( ( message = GetMsg( reg->Stack_MsgPort ) ) )
		{
			ReplyMsg( message );
		}

		USB2_Reg_Unregister( reg );
	}

	return ( result );
}

// --

U8
MIDI_CheckEndpoint( struct USB2_Interface *ifc, struct USB2_Register *reg, U8 alt, U8 address )
{
	return ( InspectGroups( ifc, reg, alt, address, 0, NULL ) );
}

// --

BOOL
MIDI_CheckEndpointPair( struct USB2_Interface *ifc, struct USB2_Register *reg, U8 alt,
	U8 out, U8 in, U8 *outType, U8 *inType )
{
	*outType = InspectGroups( ifc, reg, alt, out, in, inType );

	return ( *outType != 0 );
}

// --

S32
MIDI_Groups( struct USB2_Interface *ifc, U8 alt )
{
	if ( ! InspectGroups( ifc, NULL, alt, 0, 0, NULL ) )
	{
		FPrintf( ErrorOutput(), "Could not read MIDI 2.0 Group Terminal Blocks.\n" );

		return ( RETURN_FAIL );
	}

	return ( RETURN_OK );
}

// --
