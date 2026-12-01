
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
ReadGroupBlocks( struct USB2_EPResource *resource, U32 number, U8 alt, U8 *data, U16 length )
{
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 error;

	if ( ( ! resource ) || ( ! resource->SetupData ) || ( ! resource->IORequests ) || ( ! resource->IORequests[0] ) )
	{
		return ( FALSE );
	}

	io = resource->IORequests[0];
	setup = resource->SetupData;
	setup->RequestType = REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface;
	setup->RequestCode = REQCODE_Get_Descriptor;
	setup->Value = LE_SWAP16( ( MIDI_CS_GROUP_BLOCK << 8 ) | alt );
	setup->Index = LE_SWAP16( number );
	setup->Length = LE_SWAP16( length );
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = 2000000;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	return ( ( ! error ) && ( io->io_Actual == length ) );
}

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
ShowGroups( const struct MIDIGroupEndpoint *endpoints, const U8 **blocks )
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

S32
MIDI_Groups( struct USB2_Interface *ifc, U8 alt )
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
	S32 result;

	reg = NULL;
	data = NULL;
	result = RETURN_FAIL;

	config = MIDI_LoadConfig( ifc, &size );

	if ( ! config )
	{
		goto bailout;
	}

	setting = MIDI_FindSetting( config, size, ifc->IFC_Num, 2 );

	memset( endpoints, 0, sizeof( endpoints ) );

	if ( ( ! setting ) || ( setting[3] != alt ) || ( ! MIDI_EndpointGroups( setting, config + size, endpoints ) ) )
	{
		goto bailout;
	}

	reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2MIDI groups", TAG_END );

	if ( ! reg )
	{
		goto bailout;
	}

	if ( ( ! ReadGroupBlocks( reg->Res_Control, ifc->IFC_Num, alt, header, sizeof( header ) ) ) ||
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

	if ( ( ReadGroupBlocks( reg->Res_Control, ifc->IFC_Num, alt, data, length ) ) &&
		( ! memcmp( header, data, sizeof( header ) ) ) && ( GroupBlockMap( data, length, blocks ) ) &&
		( ShowGroups( endpoints, blocks ) ) )
	{
		result = RETURN_OK;
	}

bailout:
	FreeVec( data );

	FreeVec( config );

	if ( reg )
	{
		while ( ( message = GetMsg( reg->Stack_MsgPort ) ) )
		{
			ReplyMsg( message );
		}

		USB2_Reg_Unregister( reg );
	}

	if ( result != RETURN_OK )
	{
		FPrintf( ErrorOutput(), "Could not read MIDI 2.0 Group Terminal Blocks.\n" );
	}

	return ( result );
}

// --
