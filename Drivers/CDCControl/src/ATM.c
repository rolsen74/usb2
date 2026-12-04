
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

#define CDC_ATM_TYPE_1 0x02
#define CDC_ATM_TYPE_2 0x04
#define CDC_ATM_TYPE_3 0x08
#define CDC_ATM_VC_STATISTICS 0x18

// --

S32
CDC_ATMEndpoints( const struct CDCInterface *cdc, U8 number, U8 alternate, struct CDCISDNEndpoints *endpoints )
{
	static const struct CDCISDNEndpoints empty;
	struct CDCISDNEndpoint *endpoint;

	const U8 *desc;
	U32 offset;
	U32 length;
	U8 type;
	S32 idle;
	S32 selected;
	S32 found;

	if ( ( ! alternate ) || ( ! CDC_HasMember( cdc, number ) ) )
	{
		return ( FALSE );
	}

	*endpoints = empty;
	idle = FALSE;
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

			if ( ( length >= 9 ) && ( desc[2] == number ) && ( ! desc[3] ) &&
				( ! desc[4] ) && ( desc[5] == USBCLASS_CDC_Data ) && ( ! desc[6] ) && ( ! desc[7] ) )
			{
				idle = TRUE;
			}

			if ( selected )
			{
				if ( ( found ) || ( desc[4] != 2 ) || ( desc[5] != USBCLASS_CDC_Data ) || ( desc[6] ) || ( desc[7] ) )
				{
					return ( FALSE );
				}

				found = TRUE;
			}
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) ||
				( ! ( desc[2] & EPADR_EndPoint_Mask ) ) || ( desc[2] & 0x70 ) ||
				( ! ( ( desc[4] | ( (U32) desc[5] << 8 ) ) & 0x7ff ) ) )
			{
				return ( FALSE );
			}

			type = desc[3] & EPATT_Type_Mask;
			endpoint = ( desc[2] & EPADR_Dir_In ) ? &endpoints->In : &endpoints->Out;

			if ( ( endpoint->Type ) ||
				( ( type != EPATT_Type_Bulk ) && ( type != EPATT_Type_Isochronous ) ) )
			{
				return ( FALSE );
			}

			if ( ( type == EPATT_Type_Isochronous ) &&
				( ! CDC_ISOEndpointSize( cdc, desc, cdc->ConfigSize - offset, endpoint ) ) )
			{
				return ( FALSE );
			}

			endpoint->Type = type;
			endpoint->Address = desc[2];
		}
	}

	return ( ( idle ) && ( found ) && ( endpoints->In.Type ) && ( endpoints->Out.Type ) );
}

// --

S32
CDC_ATMConfig( struct CDCInterface *cdc )
{
	struct CDCISDNEndpoints endpoints;

	const U8 *desc;
	const U8 *members;
	U32 offset;
	U32 length;
	U16 endpoint;

	if ( cdc->Info.Protocol )
	{
		return ( FALSE );
	}

	desc = CDC_FindFunctional( cdc, 0x10, 12 );

	if ( ( ! desc ) || ( desc[0] != 12 ) || ( ! desc[3] ) ||
		( ! ( desc[4] & CDC_ATM_TYPE_1 ) ) || ( desc[4] & ~0x0e ) || ( desc[5] & ~0x1f ) )
	{
		return ( FALSE );
	}

	cdc->ATMFormats = desc[4];
	cdc->ATMStatistics = desc[5];
	cdc->ATMType2Limit = desc[6] | ( (U16) desc[7] << 8 );
	cdc->ATMType3Limit = desc[8] | ( (U16) desc[9] << 8 );

	if ( ( ( desc[4] & CDC_ATM_TYPE_2 ) && ( cdc->ATMType2Limit < 52 ) ) ||
		( ( desc[4] & CDC_ATM_TYPE_3 ) && ( cdc->ATMType3Limit < 5 ) ) ||
		( ( desc[5] & CDC_ATM_VC_STATISTICS ) && ( ! ( desc[4] & CDC_ATM_TYPE_3 ) ) ) )
	{
		return ( FALSE );
	}

	members = CDC_FindFunctional( cdc, 0x06, 5 );

	if ( ( ! members ) || ( members[3] != cdc->Info.InterfaceNumber ) )
	{
		return ( FALSE );
	}

	endpoint = 0;

	if ( CDC_NoticeEndpoint( cdc, &endpoint, FALSE, FALSE ) < 0 )
	{
		return ( FALSE );
	}

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			break;
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) && ( desc[3] ) &&
			( desc[5] == USBCLASS_CDC_Data ) && ( desc[4] == 2 ) && ( CDC_ATMEndpoints( cdc, desc[2], desc[3], &endpoints ) ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

S32
CDC_ATMRequest( const struct CDCInterface *cdc, const struct CDCRequest *request )
{
	const struct USB2_CDCCommand *command;

	command = &request->Command;

	switch ( command->Request )
	{
		case CDC_ATM_SET_FORMAT:
			return ( ( cdc->Channels ) && ( ! cdc->Channels->Closing ) &&
				( cdc->ATMFormats & ( 1U << command->Value ) ) );
		case 0x51:
		{
			switch ( command->Value )
			{
				case 1: return ( cdc->ATMStatistics & 0x02 );
				case 2: return ( cdc->ATMStatistics & 0x01 );
				case 3: return ( TRUE );
				case 4: return ( cdc->ATMFormats & CDC_ATM_TYPE_3 );
				case 5: return ( TRUE );
				case 6: return ( cdc->ATMStatistics & 0x04 );
			}

			return ( FALSE );
		}
		case CDC_ATM_SET_VC:
			return ( ( cdc->ATMFormats & CDC_ATM_TYPE_3 ) && ( cdc->ATMStatistics & CDC_ATM_VC_STATISTICS ) );
		case 0x53:
			return ( ( cdc->ATMVirtualCircuit ) && ( command->Value ) &&
				( cdc->ATMStatistics & ( command->Value == 1 ? 0x10 : 0x08 ) ) );
		default:
			return ( TRUE );
	}
}

// --

U32
CDC_ATMLimit( const struct CDCInterface *cdc )
{
	return ( cdc->ATMFormat == 2 ? cdc->ATMType2Limit : cdc->ATMType3Limit );
}

// --

S32
CDC_ATMValidFrame( U8 format, U32 limit, const U8 *data, U32 length )
{
	U8 pti;

	if ( format == 1 )
	{
		return ( ( length ) && ( length % CDC_ATM_CELL_SIZE == 0 ) );
	}

	if ( ( length < 5 ) || ( length > limit ) )
	{
		return ( FALSE );
	}

	if ( format == 2 )
	{
		return ( ( length - 4 ) % 48 == 0 );
	}

	// PTI 0-3 carries an AAL5 SDU. OAM and RM use one cell payload.
	pti = ( data[3] >> 1 ) & 7;

	return ( ( pti < 4 ) || ( ( pti < 7 ) && ( length == 52 ) ) );
}

// --

S32
CDC_ATMValidData( const struct CDCInterface *cdc, const U8 *data, U32 length )
{
	return ( CDC_ATMValidFrame( cdc->ATMFormat, CDC_ATMLimit( cdc ), data, length ) );
}

// --
