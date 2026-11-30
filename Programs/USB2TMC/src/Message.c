
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

void
TMC_Header( U8 *buffer, U8 message, U8 tag, U32 length, U8 attributes )
{
	buffer[0] = message;
	buffer[1] = tag;
	buffer[2] = tag ^ 0xff;
	buffer[3] = 0;
	buffer[4] = length;
	buffer[5] = length >> 8;
	buffer[6] = length >> 16;
	buffer[7] = length >> 24;
	buffer[8] = attributes;
	buffer[9] = 0;
	buffer[10] = 0;
	buffer[11] = 0;
}

// --

void
TMC_RequestIn( U8 *buffer, U8 tag, U32 length, S32 termchar )
{
	TMC_Header( buffer, TMC_MSG_IN, tag, length, termchar == TMC_NO_TERMCHAR ? 0 : TMC_TERMCHAR );

	if ( termchar != TMC_NO_TERMCHAR )
	{
		buffer[9] = termchar;
	}
}

// --

BOOL
TMC_CheckReply( const U8 *buffer, U32 actual, U8 tag, U32 wanted, U32 *length, U8 *attributes )
{
	U32 size;
	U8 inverse;

	inverse = tag ^ 0xff;

	if ( ( actual < TMC_HEADER ) || ( buffer[0] != TMC_MSG_IN ) ||
		( buffer[1] != tag ) || ( buffer[2] != inverse ) || ( buffer[3] ) ||
		( buffer[8] & ~( TMC_EOM | TMC_TERMCHAR ) ) || ( buffer[9] ) || ( buffer[10] ) || ( buffer[11] ) )
	{
		return ( FALSE );
	}

	size = (U32) buffer[4] | ( (U32) buffer[5] << 8 ) | ( (U32) buffer[6] << 16 ) | ( (U32) buffer[7] << 24 );

	if ( ( size > wanted ) || ( ( ! size ) && ( ! ( buffer[8] & TMC_EOM ) ) ) )
	{
		return ( FALSE );
	}

	*length = size;
	*attributes = buffer[8];

	return ( TRUE );
}

// --
