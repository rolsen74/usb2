
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include <devices/usb2iso.h>
#include "../../../inc_Private/usb2_cdc_isdn.h"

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

static S32
SetISOSize( const struct CDCInterface *cdc, const U8 *desc, U32 remaining, struct CDCISDNEndpoint *endpoint )
{
	U32 speed;
	U32 packet;
	U32 transactions;
	U32 capacity;

	if ( ( ! desc[6] ) || ( desc[6] > 16 ) || ( desc[5] & 0xe0 ) ||
		( desc[3] & 0x10 ) )
	{
		return ( FALSE );
	}

	if ( cdc->USB->USB2_Attr_Get( cdc->Info.FunctionID, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) != sizeof( speed ) )
	{
		return ( FALSE );
	}

	packet = desc[4] | ( (U32) ( desc[5] & 7 ) << 8 );
	transactions = ( desc[5] >> 3 ) & 3;

	if ( ( speed < USBSPEED_Full ) || ( speed > USBSPEED_Super ) ||
		( packet > ( speed == USBSPEED_Full ? 1023U : 1024U ) ) ||
		( ( speed != USBSPEED_High ) && ( transactions ) ) || ( transactions == 3 ) )
	{
		return ( FALSE );
	}

	capacity = packet * ( transactions + 1 );
	endpoint->Stride = capacity;

	if ( speed == USBSPEED_Super )
	{
		capacity = USB2_SSIsoCapacity( desc + desc[0], remaining - desc[0], packet );

		if ( ( capacity ) && ( desc[desc[0] + 2] ) )
		{
			endpoint->Stride = capacity;
		}
	}

	endpoint->Capacity = capacity;
	endpoint->Period = ( speed == USBSPEED_Full ? 1000U : 125U ) << ( desc[6] - 1 );

	return ( capacity != 0 );
}

// --

S32
CDC_ISDNEndpoints( const struct CDCInterface *cdc, U8 number, U8 alternate, struct CDCISDNEndpoints *endpoints )
{
	struct CDCISDNTopology topology;
	struct CDCISDNEndpoint *endpoint;

	const U8 *desc;
	U32 offset;
	U32 length;
	U8 expected;
	U8 type;
	S32 selected;
	S32 found;

	endpoints->In.Type = 0;
	endpoints->Out.Type = 0;
	expected = 0;
	selected = FALSE;
	found = FALSE;

	if ( ( ! CDC_ISDNTopology( cdc->Config, cdc->ConfigSize, cdc->Info.InterfaceNumber, &topology ) ) ||
		( ! topology.Members[number] ) )
	{
		return ( FALSE );
	}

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
			selected = ( length >= 9 ) && ( desc[2] == number ) && ( desc[3] == alternate );

			if ( selected )
			{
				if ( ( found ) || ( ! desc[4] ) || ( desc[4] > 2 ) ||
					( desc[5] != USBCLASS_CDC_Data ) || ( desc[6] ) )
				{
					return ( FALSE );
				}

				expected = desc[4];
				found = TRUE;
			}
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( ! ( desc[2] & EPADR_EndPoint_Mask ) ) || ( desc[2] & 0x70 ) ||
				( ! ( desc[4] | ( desc[5] & 7 ) ) ) )
			{
				return ( FALSE );
			}

			type = desc[3] & EPATT_Type_Mask;
			endpoint = ( desc[2] & EPADR_Dir_Mask ) ? &endpoints->In : &endpoints->Out;

			if ( ( endpoint->Type ) || ( ! expected ) ||
				( ( type != EPATT_Type_Bulk ) && ( type != EPATT_Type_Isochronous ) ) )
			{
				return ( FALSE );
			}

			if ( ( type == EPATT_Type_Isochronous ) && ( ! SetISOSize( cdc, desc, cdc->ConfigSize - offset, endpoint ) ) )
			{
				return ( FALSE );
			}

			endpoint->Type = type;
			expected--;
		}
	}

	return ( ( found ) && ( ! expected ) &&
		( ( ! endpoints->In.Type ) || ( ! endpoints->Out.Type ) || ( endpoints->In.Type == endpoints->Out.Type ) ) );
}

// --

S32
CDC_CAPIMember( const struct CDCInterface *cdc, U8 number, U8 alternate )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 index;
	U8 directions;
	U8 direction;
	S32 control;
	S32 selected;
	S32 found;
	S32 member;
	S32 union_found;

	directions = 0;
	control = FALSE;
	selected = FALSE;
	found = FALSE;
	member = FALSE;
	union_found = FALSE;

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

			control = ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );
			selected = ( desc[2] == number ) && ( desc[3] == alternate );

			if ( selected )
			{
				if ( ( found ) || ( desc[4] != 2 ) || ( desc[5] != USBCLASS_CDC_Data ) ||
					( desc[6] ) || ( desc[7] != 0x93 ) )
				{
					return ( FALSE );
				}

				found = TRUE;
			}
		}
		else if ( ( control ) && ( desc[1] == 0x24 ) && ( length >= 3 ) && ( desc[2] == 0x06 ) )
		{
			if ( ( union_found ) || ( length < 5 ) || ( desc[3] != cdc->Info.InterfaceNumber ) )
			{
				return ( FALSE );
			}

			union_found = TRUE;

			for ( index = 4; index < length; index++ )
			{
				if ( desc[index] == number )
				{
					if ( member )
					{
						return ( FALSE );
					}

					member = TRUE;
				}
			}
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( ! ( desc[2] & EPADR_EndPoint_Mask ) ) ||
				( desc[2] & 0x70 ) || ( ! ( ( (U32) desc[5] << 8 | desc[4] ) & 0x7ff ) ) ||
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

	return ( ( offset == cdc->ConfigSize ) && ( member ) && ( found ) && ( directions == 3 ) );
}

// --

S32
CDC_CAPIConfig( const struct CDCInterface *cdc )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	S32 number;

	if ( cdc->Info.Protocol )
	{
		return ( FALSE );
	}

	desc = CDC_FindFunctional( cdc, 0x0e, 4 );

	if ( ( ! desc ) || ( desc[0] != 4 ) )
	{
		return ( FALSE );
	}

	number = -1;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( FALSE );
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) && ( desc[2] != number ) &&
			( desc[5] == USBCLASS_CDC_Data ) && ( ! desc[6] ) && ( desc[7] == 0x93 ) &&
			( CDC_CAPIMember( cdc, desc[2], desc[3] ) ) )
		{
			if ( number >= 0 )
			{
				return ( FALSE );
			}

			number = desc[2];
		}
	}

	return ( ( offset == cdc->ConfigSize ) && ( number >= 0 ) );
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
