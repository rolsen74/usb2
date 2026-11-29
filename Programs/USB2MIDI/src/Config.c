
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"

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
MIDI_FindSetting( const U8 *config, U32 size, U32 number, U8 version )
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
			( config[2] == number ) && ( config[5] == USBCLASS_Audio ) &&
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
