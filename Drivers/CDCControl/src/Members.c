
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

S32
CDC_OBEXMember( const struct CDCInterface *cdc, U8 number, U8 alternate )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U8 setting;
	U8 directions;
	U8 direction;
	S32 selected;
	S32 control;
	S32 union_found;
	S32 idle;
	S32 active;

	if ( ! alternate )
	{
		return ( FALSE );
	}

	setting = 0;
	directions = 0;
	selected = FALSE;
	control = FALSE;
	union_found = FALSE;
	idle = FALSE;
	active = FALSE;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				return ( FALSE );
			}

			setting = desc[3];
			control = ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! setting );
			selected = ( desc[2] == number ) && ( ( ! setting ) || ( setting == alternate ) );

			if ( ! selected )
			{
				continue;
			}

			if ( ( desc[5] != USBCLASS_CDC_Data ) || ( desc[6] ) || ( desc[7] ) ||
				( desc[4] != ( setting ? 2 : 0 ) ) || ( setting ? active : idle ) )
			{
				return ( FALSE );
			}

			active |= setting != 0;
			idle |= setting == 0;
		}
		else if ( ( control ) && ( desc[1] == 0x24 ) && ( length >= 3 ) && ( desc[2] == 0x06 ) )
		{
			if ( ( union_found ) || ( length != 5 ) || ( desc[3] != cdc->Info.InterfaceNumber ) || ( desc[4] != number ) )
			{
				return ( FALSE );
			}

			union_found = TRUE;
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( ! setting ) || ( length < 7 ) || ( !( desc[2] & EPADR_EndPoint_Mask ) ) ||
				( ( desc[3] & EPATT_Type_Mask ) != EPATT_Type_Bulk ) )
			{
				return ( FALSE );
			}

			direction = ( desc[2] & EPADR_Dir_Mask ) ? 1 : 2;

			if ( directions & direction )
			{
				return ( FALSE );
			}

			directions |= direction;
		}
	}

	return ( ( offset == cdc->ConfigSize ) && ( union_found ) && ( idle ) && ( active ) && ( directions == 3 ) );
}

// --
