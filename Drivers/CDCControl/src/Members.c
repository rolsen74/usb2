
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include <devices/usb2iso.h>

// --

S32
CDC_HasMember( const struct CDCInterface *cdc, U8 number )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 member;
	U32 unions;
	S32 selected;
	S32 found;
	S32 control_in_iad;
	S32 data_in_iad;

	selected = FALSE;
	found = FALSE;
	unions = 0;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( FALSE );
		}

		if ( ( desc[1] == DSCTYPE_Interface_Association ) && ( length >= 8 ) && ( cdc->Info.SubClass != 0x08 ) )
		{
			control_in_iad = ( cdc->Info.InterfaceNumber >= desc[2] ) &&
				( cdc->Info.InterfaceNumber < (U32) desc[2] + desc[3] );
			data_in_iad = ( number >= desc[2] ) && ( number < (U32) desc[2] + desc[3] );

			if ( control_in_iad != data_in_iad )
			{
				return ( FALSE );
			}
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) && ( length >= 5 ) &&
			( desc[2] == 0x06 ) && ( desc[3] == cdc->Info.InterfaceNumber ) )
		{
			unions++;

			for ( member = 4; member < length; member++ )
			{
				if ( desc[member] == number )
				{
					found = TRUE;
				}
			}
		}
	}

	return ( ( offset == cdc->ConfigSize ) && ( found ) && ( ( unions == 1 ) || ( cdc->Info.SubClass == 0x08 ) ) );
}

// --

S32
CDC_MDLMBulkEndpoints( const struct CDCInterface *cdc, U8 number, U8 alternate, struct CDCISDNEndpoints *endpoints )
{
	static const struct CDCISDNEndpoints empty;
	struct CDCISDNEndpoint *endpoint;

	const U8 *desc;
	U32 offset;
	U32 length;
	U32 count;
	U32 expected;
	S32 selected;
	S32 found;

	if ( ! CDC_HasMember( cdc, number ) )
	{
		return ( FALSE );
	}

	*endpoints = empty;
	count = 0;
	expected = 0;
	selected = FALSE;
	found = FALSE;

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
				if ( ( found ) || ( desc[5] != USBCLASS_CDC_Data ) || ( desc[6] ) ||
					( ! desc[4] ) || ( desc[4] > 2 ) )
				{
					return ( FALSE );
				}

				expected = desc[4];
				found = TRUE;
			}
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( ! EPADR_Dir_Number( desc[2] ) ) || ( desc[2] & 0x70 ) ||
				( ( desc[3] & EPATT_Type_Mask ) != EPATT_Type_Bulk ) || ( ! ( desc[4] | ( desc[5] & 7 ) ) ) )
			{
				return ( FALSE );
			}

			endpoint = ( desc[2] & EPADR_Dir_Mask ) ? &endpoints->In : &endpoints->Out;

			if ( endpoint->Type )
			{
				return ( FALSE );
			}

			endpoint->Type = EPATT_Type_Bulk;
			endpoint->Address = desc[2];
			count++;
		}
	}

	return ( ( found ) && ( count == expected ) );
}

// --

S32
CDC_ISOEndpointSize( const struct CDCInterface *cdc, const U8 *desc, U32 remaining, struct CDCISDNEndpoint *endpoint )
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
	endpoint->SinglePacket = transactions == 0;

	if ( speed == USBSPEED_Super )
	{
		capacity = USB2_SSIsoCapacity( desc + desc[0], remaining - desc[0], packet );

		if ( capacity )
		{
			endpoint->SinglePacket = ( capacity == packet ) &&
				( ! desc[desc[0] + 2] ) && ( ! ( desc[desc[0] + 3] & 3 ) );

			if ( desc[desc[0] + 2] )
			{
				endpoint->Stride = capacity;
			}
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
	static const struct CDCISDNEndpoints empty;
	struct CDCISDNEndpoint *endpoint;

	const U8 *desc;
	U32 offset;
	U32 length;
	U8 expected;
	U8 type;
	U8 direction;
	S32 selected;
	S32 found;

	*endpoints = empty;
	expected = 0;
	selected = FALSE;
	found = FALSE;

	if ( ! cdc->ISDN.Directions[number] )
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
			direction = ( desc[2] & EPADR_Dir_Mask ) ? CDC_ISDN_DATA_IN : CDC_ISDN_DATA_OUT;
			endpoint = direction == CDC_ISDN_DATA_IN ? &endpoints->In : &endpoints->Out;

			if ( ( ! ( cdc->ISDN.Directions[number] & direction ) ) || ( endpoint->Type ) || ( ! expected ) ||
				( ( type != EPATT_Type_Bulk ) && ( type != EPATT_Type_Isochronous ) ) )
			{
				return ( FALSE );
			}

			if ( ( type == EPATT_Type_Isochronous ) && ( ! CDC_ISOEndpointSize( cdc, desc, cdc->ConfigSize - offset, endpoint ) ) )
			{
				return ( FALSE );
			}

			endpoint->Type = type;
			endpoint->Address = desc[2];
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

S32
CDC_DataMembers( const struct CDCInterface *cdc, U8 *members )
{
	struct CDCISDNEndpoints endpoints;

	const U8 *desc;
	const U8 *association;
	U32 offset;
	U32 length;
	U32 index;
	U8 directions[USB2_CDC_MEMBER_COUNT];
	U8 number;
	U8 subclass;
	S32 found;
	S32 usable;

	subclass = cdc->Info.SubClass;

	for ( index = 0; index < USB2_CDC_MEMBER_COUNT; index++ )
	{
		members[index] = 0;
		directions[index] = 0;
	}

	association = CDC_FindFunctional( cdc, 0x06, 5 );

	if ( ( ! association ) || ( association[3] != cdc->Info.InterfaceNumber ) )
	{
		return ( FALSE );
	}

	for ( index = 4; index < association[0]; index++ )
	{
		number = association[index];

		if ( ! CDC_HasMember( cdc, number ) )
		{
			return ( FALSE );
		}

		members[number] = 2;
	}

	found = FALSE;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( FALSE );
		}

		if ( ( length < 9 ) || ( desc[1] != DSCTYPE_Interface ) ||
			( desc[5] != USBCLASS_CDC_Data ) || ( ! desc[4] ) || ( ! members[desc[2]] ) || ( ( subclass != 4 ) && ( members[desc[2]] != 2 ) ) )
		{
			continue;
		}

		number = desc[2];

		switch ( subclass )
		{
			case 0x04:
				usable = CDC_ISDNEndpoints( cdc, number, desc[3], &endpoints );

				if ( usable )
				{
					directions[number] |= ( endpoints.In.Type ? CDC_ISDN_DATA_IN : 0 ) |
						( endpoints.Out.Type ? CDC_ISDN_DATA_OUT : 0 );
				}
				break;

			case 0x05:
				usable = CDC_CAPIMember( cdc, number, desc[3] );
				break;

			case 0x07:
				usable = CDC_ATMEndpoints( cdc, number, desc[3], &endpoints );
				break;

			case 0x0a:
				usable = CDC_MDLMBulkEndpoints( cdc, number, desc[3], &endpoints );
				break;

			case 0x0b:
				usable = CDC_OBEXMember( cdc, number, desc[3] );
				break;

			default:
				return ( FALSE );
		}

		if ( usable )
		{
			members[number] = 1;
			found = TRUE;
		}
	}

	for ( index = 0; index < USB2_CDC_MEMBER_COUNT; index++ )
	{
		if ( ( subclass == 4 ) && ( cdc->ISDN.Directions[index] & ~directions[index] ) )
		{
			return ( FALSE );
		}

		members[index] = members[index] == 1;
	}

	return ( ( offset == cdc->ConfigSize ) && ( found ) );
}

// --
