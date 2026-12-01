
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

S32
CDC_ISDNTopology( const U8 *config, U32 size, U8 control, struct CDCISDNTopology *topology )
{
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
			}
		}
	}

	return ( ( offset == size ) && ( control_found ) );
}

// --
