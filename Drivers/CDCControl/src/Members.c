
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

S32
CDC_HasMember( const struct CDCInterface *cdc, U8 number )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 member;
	S32 selected;

	selected = FALSE;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) && ( length >= 5 ) &&
			( desc[2] == 0x06 ) && ( desc[3] == cdc->Info.InterfaceNumber ) )
		{
			for ( member = 4; member < length; member++ )
			{
				if ( desc[member] == number )
				{
					return ( TRUE );
				}
			}
		}
	}

	return ( FALSE );
}

// --
