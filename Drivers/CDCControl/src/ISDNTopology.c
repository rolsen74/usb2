
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <devices/usb2.h>
#include "../../../inc_Private/usb2_cdc_isdn.h"

// --

// ISDN 1.2 Tables 4–8. The three descriptors with child pins have at least one.
static S32
ValidDescriptorLength( U8 subtype, U32 length )
{
	switch ( subtype )
	{
		case CDC_ISDN_USB_TERMINAL:		return ( length >= 8 );
		case CDC_ISDN_NETWORK_TERMINAL:	return ( length == 7 );
		case CDC_ISDN_PROTOCOL_UNIT:	return ( length >= 6 );
		case CDC_ISDN_EXTENSION_UNIT:	return ( length >= 7 );
		case CDC_ISDN_MANAGEMENT:		return ( length == 4 );
		default:						return ( TRUE );
	}
}

// --

static U8
FirstChild( const U8 *desc )
{
	switch ( desc[2] )
	{
		case CDC_ISDN_USB_TERMINAL:		return ( 7 );
		case CDC_ISDN_PROTOCOL_UNIT:	return ( 5 );
		case CDC_ISDN_EXTENSION_UNIT:	return ( 6 );
		default:						return ( desc[0] );
	}
}

// --

static S32
ValidGraph( const U8 *const *entities )
{
	const U8 *desc;
	U8 next[256];
	U8 path[256];
	U8 state[256];
	U8 id;
	U8 child;
	U32 depth;
	U32 entity;

	for ( entity = 1; entity < 256; entity++ )
	{
		state[entity] = 0;
	}

	for ( entity = 1; entity < 256; entity++ )
	{
		if ( ( ! entities[entity] ) || ( state[entity] ) )
		{
			continue;
		}

		depth = 1;
		path[0] = entity;
		state[entity] = 1;

		next[entity] = FirstChild( entities[entity] );

		while ( depth )
		{
			id = path[depth - 1];
			desc = entities[id];

			if ( next[id] == desc[0] )
			{
				state[id] = 2;
				depth--;

				continue;
			}

			child = desc[next[id]++];

			if ( ( ! child ) || ( ! entities[child] ) ||
				( entities[child][2] == CDC_ISDN_USB_TERMINAL ) || ( state[child] == 1 ) )
			{
				return ( FALSE );
			}

			if ( ! state[child] )
			{
				path[depth++] = child;
				state[child] = 1;

				next[child] = FirstChild( entities[child] );
			}
		}
	}

	return ( TRUE );
}

// --

static S32
ValidDataInterfaces( const U8 *config, U32 size, const struct CDCISDNTopology *topology )
{
	const U8 *desc;
	U8 directions[256];
	U8 default_alternate[256];
	U8 number;
	U8 type;
	U8 endpoint_type;
	U8 direction;
	U8 alternate_directions;
	U8 endpoints;
	U8 expected;
	U32 offset;
	U32 index;
	S32 selected;
	S32 valid;

	selected = FALSE;
	number = 0;
	alternate_directions = 0;
	endpoint_type = 0;
	endpoints = 0;
	expected = 0;
	valid = FALSE;

	for ( index = 0; index < 256; index++ )
	{
		directions[index] = 0;
		default_alternate[index] = FALSE;
	}

	// Descriptor framing has already been checked. An inactive alternate may have no endpoints.
	for ( offset = 0; offset <= size; offset += desc[0] )
	{
		desc = config + offset;

		if ( ( offset == size ) || ( desc[1] == DSCTYPE_Interface ) )
		{
			if ( ( valid ) && ( endpoints == expected ) && ( ! ( alternate_directions & ~topology->Directions[number] ) ) )
			{
				directions[number] |= alternate_directions;
			}

			if ( offset == size )
			{
				break;
			}

			number = desc[2];
			selected = topology->Members[number];
			expected = desc[4];
			endpoints = 0;
			alternate_directions = 0;
			endpoint_type = 0;
			valid = ( selected ) && ( expected <= 2 );

			if ( ( selected ) && ( ( desc[5] != USBCLASS_CDC_Data ) || ( desc[6] ) ) )
			{
				return ( FALSE );
			}

			if ( ( selected ) && ( ! desc[3] ) )
			{
				default_alternate[number] = TRUE;
			}
		}
		else if ( ( valid ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( desc[0] < 7 ) || ( endpoints == expected ) )
			{
				valid = FALSE;

				continue;
			}

			type = desc[3] & EPATT_Type_Mask;
			direction = ( desc[2] & EPADR_Dir_Mask ) ? CDC_ISDN_DATA_IN : CDC_ISDN_DATA_OUT;

			if ( ( ( type != EPATT_Type_Bulk ) && ( type != EPATT_Type_Isochronous ) ) ||
				( ( endpoint_type ) && ( endpoint_type != type ) ) || ( alternate_directions & direction ) ||
				( ! ( desc[2] & EPADR_EndPoint_Mask ) ) || ( desc[2] & 0x70 ) ||
				( ! ( desc[4] | ( desc[5] & 7 ) ) ) )
			{
				valid = FALSE;

				continue;
			}

			alternate_directions |= direction;
			endpoint_type = type;
			endpoints++;
		}
	}

	for ( index = 0; index < 256; index++ )
	{
		if ( ( ( topology->Members[index] ) && ( ! default_alternate[index] ) ) ||
			( topology->Directions[index] & ~directions[index] ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

S32
CDC_ISDNTopology( const U8 *config, U32 size, U8 control, struct CDCISDNTopology *topology )
{
	const U8 *entities[256];
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 index;
	U8 subtype;
	S32 selected;
	S32 control_found;
	S32 management_found;
	S32 union_found;

	topology->Capabilities = 0;
	selected = FALSE;
	control_found = FALSE;
	management_found = FALSE;
	union_found = FALSE;

	if ( ! config )
	{
		return ( FALSE );
	}

	for ( index = 0; index < sizeof( topology->Entities ); index++ )
	{
		topology->Entities[index] = 0;
		topology->Members[index] = 0;
		topology->Directions[index] = 0;
		topology->WrapperDirections[index] = 0;
		entities[index] = NULL;
	}

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				return ( FALSE );
			}

			// Requests use the default alternate of the Communications interface.
			selected = ( desc[2] == control ) && ( ! desc[3] );

			if ( selected )
			{
				if ( ( control_found ) || ( desc[5] != USBCLASS_CDC_Control ) || ( desc[6] != 0x04 ) )
				{
					return ( FALSE );
				}

				control_found = TRUE;
			}
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) )
		{
			if ( length < 3 )
			{
				return ( FALSE );
			}

			subtype = desc[2];

			if ( ! ValidDescriptorLength( subtype, length ) )
			{
				return ( FALSE );
			}

			if ( subtype == 0x06 )
			{
				if ( ( union_found ) || ( length < 5 ) || ( desc[3] != control ) )
				{
					return ( FALSE );
				}

				union_found = TRUE;

				for ( index = 4; index < length; index++ )
				{
					if ( ( desc[index] == control ) || ( topology->Members[desc[index]] ) )
					{
						return ( FALSE );
					}

					topology->Members[desc[index]] = TRUE;
				}
			}
			else if ( subtype == CDC_ISDN_MANAGEMENT )
			{
				if ( management_found )
				{
					return ( FALSE );
				}

				management_found = TRUE;
				topology->Capabilities = desc[3];
			}
			else if ( ( subtype >= CDC_ISDN_USB_TERMINAL ) && ( subtype <= CDC_ISDN_EXTENSION_UNIT ) )
			{
				if ( ( ! desc[3] ) || ( topology->Entities[desc[3]] ) )
				{
					return ( FALSE );
				}

				topology->Entities[desc[3]] = subtype;
				entities[desc[3]] = desc;
			}
		}
	}

	if ( ( offset != size ) || ( ! control_found ) || ( ! ValidGraph( entities ) ) )
	{
		return ( FALSE );
	}

	for ( index = 1; index < 256; index++ )
	{
		if ( topology->Entities[index] == CDC_ISDN_USB_TERMINAL )
		{
			desc = entities[index];

			if ( ( ! topology->Members[desc[4]] ) || ( ! topology->Members[desc[5]] ) || ( desc[6] & 0xfe ) )
			{
				return ( FALSE );
			}

			topology->TerminalIn[index] = desc[4];
			topology->TerminalOut[index] = desc[5];
			topology->Directions[desc[4]] |= CDC_ISDN_DATA_IN;
			topology->Directions[desc[5]] |= CDC_ISDN_DATA_OUT;

			if ( desc[6] & 1 )
			{
				topology->WrapperDirections[desc[4]] |= CDC_ISDN_DATA_IN;
				topology->WrapperDirections[desc[5]] |= CDC_ISDN_DATA_OUT;
			}
		}
	}

	return ( ValidDataInterfaces( config, size, topology ) );
}

// --
