
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

#define CDC_TELEPHONE_HEADER_SIZE 8
#define CDC_TELEPHONE_CALL_STATE 0x28
#define CDC_TELEPHONE_LINE_STATE 0x23

// --

S32
CDC_PSTNNoticeHeader( const struct CDCInterface *cdc, const U8 *data, U32 payload )
{
	if ( data[1] == CDC_TELEPHONE_LINE_STATE )
	{
		return ( ( cdc->TelephoneStates & 0x20 ) && ( data[2] <= 3 ) && ( ! data[3] ) );
	}

	if ( data[1] != CDC_TELEPHONE_CALL_STATE )
	{
		return ( FALSE );
	}

	switch ( data[2] )
	{
		case 1:
		case 2:
			return ( ! payload );
		case 3:
		case 4:
			return ( payload == 1 );
		case 5:
			return ( ( payload >= 4 ) && ( payload <= 769 ) );
		default:
			return ( FALSE );
	}
}

// --

static S32
ValidCallerID( const U8 *data, U32 length )
{
	U32 field;
	U32 offset;

	// Ring pattern followed by the length-prefixed time, number and name.
	offset = CDC_TELEPHONE_HEADER_SIZE + 1;

	for ( field = 0; field < 3; field++ )
	{
		if ( offset >= length )
		{
			return ( FALSE );
		}

		offset += 1 + data[offset];
	}

	return ( offset == length );
}

// --

S32
CDC_PSTNNoticePayload( const U8 *data, U32 length )
{
	return ( ( data[1] != CDC_TELEPHONE_CALL_STATE ) || ( data[2] != 5 ) || ( ValidCallerID( data, length ) ) );
}

// --
