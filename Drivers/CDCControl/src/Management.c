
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
CDC_ManagementConfig( struct CDCInterface *cdc )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U16 max_command;
	U16 endpoint;
	U8 protocol;
	S32 selected;
	S32 header;
	S32 external;

	protocol = cdc->Info.Protocol;
	selected = FALSE;
	header = FALSE;
	external = FALSE;
	max_command = 0;
	endpoint = 0;

	if ( ( ! protocol ) || ( ( protocol > 6 ) && ( protocol != 0xfe ) ) )
	{
		return ( FALSE );
	}

	for ( offset = 0; offset < cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( FALSE );
		}

		if ( ( selected ) && ( ! header ) )
		{
			if ( ( length != 5 ) || ( desc[1] != 0x24 ) || ( desc[2] ) )
			{
				return ( FALSE );
			}

			header = TRUE;

			continue;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( selected )
			{
				break;
			}

			selected = ( length >= 9 ) && ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );

			if ( ( selected ) && ( ( desc[4] != 1 ) || ( desc[5] != USBCLASS_CDC_Control ) ||
				( desc[6] != 0x09 ) || ( desc[7] != protocol ) ) )
			{
				return ( FALSE );
			}
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) )
		{
			if ( ( length < 3 ) || ( ! desc[2] ) )
			{
				return ( FALSE );
			}

			if ( desc[2] == 0x14 )
			{
				if ( ( length != 7 ) || ( max_command ) )
				{
					return ( FALSE );
				}

				max_command = desc[5] | ( (U16) desc[6] << 8 );

				if ( max_command < 256 )
				{
					return ( FALSE );
				}
			}
			else if ( desc[2] == 0x16 )
			{
				if ( ( protocol != 0xfe ) || ( length != 22 ) || ( external ) )
				{
					return ( FALSE );
				}

				external = TRUE;
			}
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( endpoint ) || ( desc[2] < 0x81 ) || ( desc[2] > 0x8f ) ||
				( ( desc[3] & EPATT_Type_Mask ) != EPATT_Type_Interrupt ) ||
				( ! ( desc[4] | ( desc[5] & 7 ) ) ) || ( ! desc[6] ) )
			{
				return ( FALSE );
			}

			endpoint = desc[2];
		}
	}

	if ( ( ! max_command ) || ( ! endpoint ) || ( ( protocol == 0xfe ) && ( ! external ) ) )
	{
		return ( FALSE );
	}

	cdc->MaxCommand = max_command;
	cdc->ManagementEndpoint = endpoint;

	return ( TRUE );
}

// --
