
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"
#include <stdio.h>
#include <string.h>

// --

#define UMP_NAME_BYTES 14U
#define UMP_FUNCTION_BLOCK_NAME_BYTES 13U
#define UMP_FUNCTION_BLOCK_NAME_MAX 91U
#define UMP_PRODUCT_ID_MAX 42U
#define UMP_NAME_COMPLETE 0
#define UMP_NAME_START 1
#define UMP_NAME_CONTINUE 2
#define UMP_NAME_END 3

// --

static BOOL
ValidUTF8( const U8 *bytes, U32 length )
{
	U32 idx;
	U32 count;
	U32 code;
	U32 minimum;
	U8 byte;

	idx = 0;

	while ( idx < length )
	{
		byte = bytes[idx++];

		if ( byte < 0x80 )
		{
			continue;
		}

		if ( ( byte >= 0xc2 ) && ( byte <= 0xdf ) )
		{
			count = 1;
			code = byte & 0x1f;
			minimum = 0x80;
		}
		else if ( ( byte >= 0xe0 ) && ( byte <= 0xef ) )
		{
			count = 2;
			code = byte & 0x0f;
			minimum = 0x800;
		}
		else if ( ( byte >= 0xf0 ) && ( byte <= 0xf4 ) )
		{
			count = 3;
			code = byte & 7;
			minimum = 0x10000;
		}
		else
		{
			return ( FALSE );
		}

		if ( count > length - idx )
		{
			return ( FALSE );
		}

		while ( count-- )
		{
			byte = bytes[idx++];

			if ( ( byte & 0xc0 ) != 0x80 )
			{
				return ( FALSE );
			}

			code = ( code << 6 ) | ( byte & 0x3f );
		}

		if ( ( code < minimum ) || ( code > 0x10ffff ) || ( ( code >= 0xd800 ) && ( code <= 0xdfff ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

enum MIDINameResult
MIDI_AppendEndpointText( struct MIDIEndpointName *name, const U8 *packet, enum MIDIDiscovery kind )
{
	U32 length;
	U32 chunk;
	U32 limit;
	U32 idx;
	U8 form;
	BOOL initial;
	BOOL final;

	limit = kind == MIDI_DISCOVER_PRODUCT_ID ? UMP_PRODUCT_ID_MAX :
		kind == MIDI_DISCOVER_FUNCTION_BLOCK_NAME ? UMP_FUNCTION_BLOCK_NAME_MAX : MIDI_ENDPOINT_NAME_MAX;
	chunk = kind == MIDI_DISCOVER_FUNCTION_BLOCK_NAME ? UMP_FUNCTION_BLOCK_NAME_BYTES : UMP_NAME_BYTES;
	form = ( packet[0] >> 2 ) & 3;
	initial = ( form == UMP_NAME_COMPLETE ) || ( form == UMP_NAME_START );
	final = ( form == UMP_NAME_COMPLETE ) || ( form == UMP_NAME_END );
	packet += 16 - chunk;

	if ( ( initial == ( name->Length != 0 ) ) ||
		( name->Length > limit - chunk ) ||
		( ( form == UMP_NAME_CONTINUE ) && ( name->Length == limit - chunk ) ) )
	{
		return ( MIDI_NAME_INVALID );
	}

	for ( length = 0; ( length < chunk ) && ( packet[length] ); length++ )
	{
		if ( ( kind == MIDI_DISCOVER_PRODUCT_ID ) && ( ( packet[length] < 32 ) || ( packet[length] > 126 ) ) )
		{
			return ( MIDI_NAME_INVALID );
		}
	}

	if ( ( ( ! final ) && ( length != chunk ) ) ||
		( ( kind == MIDI_DISCOVER_PRODUCT_ID ) && ( form == UMP_NAME_END ) && ( ! length ) ) )
	{
		return ( MIDI_NAME_INVALID );
	}

	for ( idx = length; idx < chunk; idx++ )
	{
		if ( packet[idx] )
		{
			return ( MIDI_NAME_INVALID );
		}
	}

	memcpy( name->Bytes + name->Length, packet, length );

	name->Length += length;

	if ( final )
	{
		return ( ( ( kind == MIDI_DISCOVER_PRODUCT_ID ) || ( ValidUTF8( name->Bytes, name->Length ) ) ) ?
			MIDI_NAME_COMPLETE : MIDI_NAME_INVALID );
	}

	return ( MIDI_NAME_MORE );
}

// --

void
MIDI_ShowEndpointText( const struct MIDIEndpointName *name, const char *label )
{
	U32 idx;
	U8 byte;

	printf( "UMP %s \"", label );

	for ( idx = 0; idx < name->Length; idx++ )
	{
		byte = name->Bytes[idx];

		if ( ( byte < 32 ) || ( byte >= 127 ) || ( byte == '"' ) || ( byte == '\\' ) )
		{
			printf( "\\x%02X", (unsigned) byte );
		}
		else
		{
			putchar( byte );
		}
	}

	puts( "\"" );
}

// --
