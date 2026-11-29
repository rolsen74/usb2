
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"
#include <ctype.h>

// --

static S32
HexDigit( U8 character )
{
	if ( ( character >= '0' ) && ( character <= '9' ) )
	{
		return ( character - '0' );
	}

	character = tolower( character );

	if ( ( character >= 'a' ) && ( character <= 'f' ) )
	{
		return ( character - 'a' + 10 );
	}

	return ( -1 );
}

// --

U32
MIDI_Parse( const char *text, U8 *buffer, U32 capacity, U8 version )
{
	U32 length;
	U32 offset;
	S32 high;
	S32 low;

	length = 0;

	while( *text )
	{
		if ( isspace( (U8) *text ) )
		{
			text++;
			continue;
		}

		if ( ( length == capacity ) || ( ! text[1] ) )
		{
			return ( 0 );
		}

		high = HexDigit( text[0] );

		low = HexDigit( text[1] );

		if ( ( high < 0 ) || ( low < 0 ) )
		{
			return ( 0 );
		}

		if ( ( version == 1 ) && ( length % MIDI_PACKET == 0 ) && ( ( low == 0 ) || ( low == 1 ) ) )
		{
			return ( 0 );
		}

		buffer[length++] = ( high << 4 ) | low;
		text += 2;
	}

	if ( length % MIDI_PACKET )
	{
		return ( 0 );
	}

	if ( version == 2 )
	{
		for( offset = 0; offset < length; )
		{
			offset += MIDI_UMPSize( buffer[offset] );

			if ( offset > length )
			{
				return ( 0 );
			}
		}

		MIDI_SwapWords( buffer, length );
	}

	return ( length );
}

// --
U32
MIDI_UMPSize( U8 first )
{
	static const U8 sizes[16] = { 4, 4, 4, 8, 8, 16, 4, 4, 8, 8, 8, 12, 12, 16, 16, 16 };

	return ( sizes[first >> 4] );
}

// --

void
MIDI_SwapWords( U8 *buffer, U32 size )
{
	U8 first;
	U8 second;

	while( size )
	{
		first = buffer[0];
		second = buffer[1];
		buffer[0] = buffer[3];
		buffer[1] = buffer[2];
		buffer[2] = second;
		buffer[3] = first;
		buffer += MIDI_PACKET;
		size -= MIDI_PACKET;
	}
}

// --
