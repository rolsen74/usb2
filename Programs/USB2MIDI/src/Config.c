
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"

// --

#define MIDI_CS_ENDPOINT 0x25
#define MIDI_MS_GENERAL_2_0 2

// --

U8 *
MIDI_LoadConfig( struct USB2_Interface *ifc, U32 *size )
{
	U8 *config;

	if ( ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigSize, size, sizeof( *size ) ) != sizeof( *size ) ) ||
		( *size < sizeof( struct USB2_Config_Desc ) ) || ( *size > 65535 ) )
	{
		return ( NULL );
	}

	config = AllocVecTags( *size, TAG_END );

	if ( ! config )
	{
		return ( NULL );
	}

	if ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigDesc, config, *size ) != *size )
	{
		FreeVec( config );

		return ( NULL );
	}

	return ( config );
}

// --

const U8 *
MIDI_FindSettingAlt( const U8 *config, U32 size, U32 number, U8 version, S32 alternate )
{
	const U8 *header;

	U32 length;

	while( size >= 2 )
	{
		length = config[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			break;
		}

		if ( ( length >= sizeof( struct USB2_Interface_Desc ) ) && ( config[1] == DSCTYPE_Interface ) &&
			( config[2] == number ) && ( ( alternate < 0 ) || ( config[3] == alternate ) ) &&
			( config[5] == USBCLASS_Audio ) &&
			( config[6] == MIDI_SUBCLASS ) && ( ! config[7] ) && ( size - length >= 7 ) )
		{
			header = config + length;

			if ( ( header[0] >= 7 ) && ( header[0] <= size - length ) &&
				( header[1] == 0x24 ) && ( header[2] == 1 ) &&
				( ! header[3] ) && ( header[4] == version ) )
			{
				return ( config );
			}
		}

		config += length;
		size -= length;
	}

	return ( NULL );
}

// --

const U8 *
MIDI_FindSetting( const U8 *config, U32 size, U32 number, U8 version )
{
	return ( MIDI_FindSettingAlt( config, size, number, version, -1 ) );
}

// --

BOOL
MIDI_EndpointGroups( const U8 *setting, const U8 *end, struct MIDIGroupEndpoint *endpoints )
{
	struct MIDIGroupEndpoint *endpoint;

	const U8 *desc;
	U32 count;
	U32 length;
	U32 slot;
	U8 type;
	U8 address;

	endpoint = NULL;
	count = 0;

	for ( desc = setting + setting[0]; desc < end; desc += length )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > (U32) ( end - desc ) ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_EndPoint )
		{
			if ( ( ( endpoint ) && ( ! endpoint->Count ) ) || ( length < 7 ) )
			{
				return ( FALSE );
			}

			address = desc[2];
			type = desc[3] & EPATT_Type_Mask;
			slot = ( address & 15 ) + ( address & EPADR_Dir_In ? 16 : 0 );
			endpoint = &endpoints[slot];

			if ( ( endpoint->Address ) || ( ! ( address & 15 ) ) || ( address & 0x70 ) ||
				( ( type != EPATT_Type_Bulk ) && ( type != EPATT_Type_Interrupt ) ) )
			{
				return ( FALSE );
			}

			endpoint->Address = address;
			endpoint->Type = type;
			count++;
		}
		else if ( desc[1] == MIDI_CS_ENDPOINT )
		{
			if ( ( ! endpoint ) || ( endpoint->Count ) || ( length < 5 ) ||
				( desc[2] != MIDI_MS_GENERAL_2_0 ) || ( desc[3] != length - 4 ) )
			{
				return ( FALSE );
			}

			endpoint->Count = desc[3];
			endpoint->IDs = desc + 4;
		}
	}

	return ( ( count == setting[4] ) && ( endpoint ) && ( endpoint->Count ) );
}

// --
