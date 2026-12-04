
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include <interfaces/usb2smartcard.h>
#include "MCTP.h"

// --

U8 *
Legacy_Config( const USB2_ID *id, U32 *size )
{
	U8 *config;

	if ( ( USB2_Attr_Get( *id, USB2Tag_Attr_ConfigSize, size, sizeof( *size ) ) != sizeof( *size ) ) ||
		( *size < 9 ) || ( *size > LEGACY_LIMIT ) )
	{
		return ( NULL );
	}

	config = malloc( *size );

	if ( ( config ) && ( USB2_Attr_Get( *id, USB2Tag_Attr_ConfigDesc, config, *size ) != *size ) )
	{
		free( config );

		config = NULL;
	}

	return ( config );
}

// --

static S32
MatchInterface( const U8 *desc, U8 base_class, U8 subclass, S32 protocol, S32 device_code )
{
	if ( ( base_class == USBCLASS_Miscellaneous ) && ( subclass == 2 ) )
	{
		// DWA without a streaming interface can identify itself by its interface alone.
		return ( ( desc[5] == USBCLASS_Wireless_Controller ) && ( desc[6] == 2 ) &&
			( ( ( desc[7] == 1 ) && ( device_code ) ) || ( desc[7] == 2 ) ) );
	}

	return ( ( ( device_code ) && ( ( ! desc[5] ) || ( desc[5] == USBCLASS_Vendor_Specific ) ) ) ||
		( ( desc[5] == base_class ) && ( desc[6] == subclass ) && ( ( protocol < 0 ) || ( desc[7] == protocol ) ) ) );
}

// --

static S32
Match( struct LegacyTarget *target, U8 base_class, U8 subclass, S32 protocol, S32 device_code, S32 alternate )
{
	const struct USB2_Device_Desc *device;

	U8 *config;
	const U8 *desc;
	U32 size;
	U32 length;
	U32 offset;
	S32 matched;
	S32 selected;
	S32 wire_adapter;
	S32 i3c;
	U32 i3c_speed;
	U32 i3c_endpoints;
	U32 i3c_descriptor;
	S32 complete;

	device = &target->Device;
	target->Protocol = protocol < 0 ? 0 : protocol;
	wire_adapter = ( base_class == USBCLASS_Miscellaneous ) && ( subclass == 2 );
	i3c = base_class == USBCLASS_I3C;
	i3c_endpoints = 0;
	i3c_descriptor = 0;
	i3c_speed = USBSPEED_High;

	if ( i3c )
	{
		USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_Speed, &i3c_speed, sizeof( i3c_speed ) );
	}

	if ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_DeviceDesc, &target->Device, sizeof( target->Device ) ) !=
		sizeof( target->Device ) )
	{
		return ( -1 );
	}

	device_code = ( device_code ) && ( device->DeviceClass == base_class ) &&
		( device->DeviceSubClass == subclass ) && ( device->DeviceProtocol == protocol );

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( -1 );
	}

	matched = FALSE;
	selected = FALSE;
	complete = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( ( alternate < 0 ) && ( selected ) &&
				( target->InputCount == 1 ) && ( target->OutputCount == 1 ) )
			{
				// Keep the first complete endpoint pair across alternate settings.
				complete = TRUE;
			}

			selected = ( ! complete ) && ( length >= 9 ) && ( desc[2] == target->Interface.IFC_Num ) &&
				( ( alternate < 0 ) || ( desc[3] == alternate ) ) &&
				( MatchInterface( desc, base_class, subclass, protocol, device_code ) );
			matched |= selected;

			if ( ( selected ) && ( i3c ) )
			{
				if ( desc[4] != 3 )
				{
					break;
				}

				// Version 1.0 predated the class-specific descriptor.
				if ( ( size - offset - length >= 2 ) && ( desc[length + 1] == USBCLASS_I3C ) )
				{
					if ( ( size - offset - length < 6 ) || ( desc[length] != 6 ) )
					{
						break;
					}

					i3c_descriptor = offset + length;
					target->I3CVersion = desc[length + 2] | ( (U16) desc[length + 3] << 8 );
					target->I3CAttributes = desc[length + 4] | ( (U16) desc[length + 5] << 8 );

					if ( ( target->I3CVersion < 0x0110 ) || ( target->I3CAttributes & ~0x003eU ) )
					{
						break;
					}
				}
			}

			if ( ( selected ) && ( alternate < 0 ) )
			{
				target->Alternate = desc[3];
				target->InputCount = 0;
				target->OutputCount = 0;
			}

			if ( ( selected ) && ( ( protocol < 0 ) || ( wire_adapter ) ) )
			{
				target->Protocol = desc[7];
			}
		}
		else if ( ( selected ) && ( i3c ) && ( desc[1] == USBCLASS_I3C ) && ( offset != i3c_descriptor ) )
		{
			break;
		}
		else if ( ( selected ) && ( i3c ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( ++i3c_endpoints > 3 ) || ( length < 7 ) || ( ! ( desc[2] & 15 ) ) || ( desc[2] & 0x70 ) )
			{
				break;
			}

			if ( desc[3] == EPATT_Type_Bulk )
			{
				if ( ( ! ( desc[4] | desc[5] ) ) ||
					( ( i3c_speed == USBSPEED_Full ) && ( ( desc[4] != 64 ) || ( desc[5] ) ) ) )
				{
					break;
				}

				if ( desc[2] & EPADR_Dir_In )
				{
					if ( target->InputCount )
					{
						break;
					}

					target->Inputs[target->InputCount++] = desc[2];
				}
				else
				{
					if ( target->OutputCount )
					{
						break;
					}

					target->Outputs[target->OutputCount++] = desc[2];
				}
			}
			else if ( ( desc[3] == EPATT_Type_Interrupt ) && ( desc[2] & EPADR_Dir_In ) &&
				( ! target->InterruptIn ) && ( ! desc[5] ) && ( desc[4] >= 4 ) && ( desc[4] <= 64 ) )
			{
				target->InterruptIn = desc[2];
			}
			else
			{
				break;
			}
		}
		else if ( ( selected ) && ( wire_adapter ) &&
			( desc[1] == LEGACY_WIRE_ADAPTER_DESC ) && ( length >= sizeof( target->Adapter ) ) )
		{
			memcpy( target->Adapter, desc, sizeof( target->Adapter ) );
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) &&
			( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Interrupt ) && ( desc[2] & EPADR_Dir_In ) )
		{
			target->InterruptIn = desc[2];
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) &&
			( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Bulk ) )
		{
			if ( desc[2] & EPADR_Dir_In )
			{
				if ( target->InputCount < sizeof( target->Inputs ) )
				{
					target->Inputs[target->InputCount++] = desc[2];
				}
			}
			else if ( target->OutputCount < sizeof( target->Outputs ) )
			{
				target->Outputs[target->OutputCount++] = desc[2];
			}
		}
	}

	free( config );

	return ( ( offset == size ) && ( matched ) && ( ( ! wire_adapter ) || ( target->Adapter[0] ) ) &&
		( ( ! i3c ) || ( ( i3c_endpoints == 3 ) && ( target->InputCount == 1 ) && ( target->OutputCount == 1 ) &&
		  ( target->InterruptIn ) && ( target->InterruptIn != target->Inputs[0] ) ) ) );
}

// --
S32
Legacy_Match( struct LegacyTarget *target, U8 base_class, U8 subclass, S32 protocol, S32 device_code, S32 alternate )
{
	return ( Match( target, base_class, subclass, protocol, device_code, alternate ) > 0 );
}

// --

S32
Legacy_ICCDMatch( struct LegacyTarget *target, U8 protocol )
{
	U8 *config;
	const U8 *desc;
	U32 size;
	U32 offset;
	U32 length;
	U32 limit;
	U8 endpoints;
	U8 count;
	S32 found;
	S32 selected;
	S32 card_descriptor;

	found = FALSE;
	selected = FALSE;
	card_descriptor = FALSE;
	endpoints = 0;
	count = 0;
	target->InterruptIn = 0;
	target->ICCDAPDU = FALSE;
	target->ICCDAPDULimit = 0;
	target->ICCDBlockLimit = 0;

	if ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_DeviceDesc, &target->Device, sizeof( target->Device ) ) !=
		sizeof( target->Device ) )
	{
		return ( FALSE );
	}

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				break;
			}

			selected = desc[2] == target->Interface.IFC_Num;

			if ( selected )
			{
				if ( ( found ) || ( desc[3] ) || ( desc[4] > ( protocol == 2 ? 1 : 0 ) ) ||
					( desc[5] != USBCLASS_Smart_Card ) || ( desc[6] ) || ( desc[7] != protocol ) )
				{
					break;
				}

				found = TRUE;
				endpoints = desc[4];
				target->Protocol = desc[7];
			}
		}
		else if ( ( selected ) && ( desc[1] == 0x21 ) )
		{
			if ( ( card_descriptor ) || ( length != 54 ) || ( desc[3] != 1 ) || ( desc[2] != 0x10 ) || ( desc[4] ) || ( desc[53] != 1 ) )
			{
				break;
			}

			limit = desc[44] | ( (U32) desc[45] << 8 ) | ( (U32) desc[46] << 16 ) | ( (U32) desc[47] << 24 );

			if ( ( limit < USB2SMARTCARD_APDU_MAX ) || ( limit > USB2SMARTCARD_EXTENDED_COMMAND_MAX ) ||
				( desc[7] | desc[8] | desc[9] | desc[43] ) || ( desc[40] != 0x40 ) || ( desc[41] != 0x08 ) ||
				( desc[48] != 0xff ) || ( desc[49] != 0xff ) ||
				( ( desc[6] == 2 ) && ( ( desc[28] != 0xfe ) || ( desc[29] | desc[30] | desc[31] ) ) ) ||
				( desc[6] == 1 ? desc[42] != 0 : ( ( desc[6] != 2 ) || ( ( desc[42] != 2 ) && ( desc[42] != 4 ) ) ) ) )
			{
				break;
			}

			target->ICCDAPDU = desc[6] == 2;
			target->ICCDAPDULimit = limit;
			target->ICCDBlockLimit = desc[42] == 4 ? limit : 0;
			card_descriptor = TRUE;
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( count == endpoints ) || ( length != 7 ) || ( ( desc[2] & 0xf0 ) != EPADR_Dir_In ) ||
				( ! ( desc[2] & 0x0f ) ) || ( desc[3] != EPATT_Type_Interrupt ) ||
				( desc[4] < 2 ) || ( desc[5] ) || ( ! desc[6] ) )
			{
				break;
			}

			target->InterruptIn = desc[2];
			count++;
		}
	}

	free( config );

	return ( ( offset == size ) && ( found ) && ( card_descriptor ) && ( count == endpoints ) );
}

// --

// A negative return means the USB descriptors could not be read.
S32
Legacy_MCTPMatch( struct LegacyTarget *target )
{
	const U8 *desc;
	U8 *config;
	U32 size;
	U32 offset;
	U32 length;
	U32 speed;
	U32 maximum;
	U8 input;
	U8 output;
	U8 alternate;
	U8 spanning;
	S32 selected;
	S32 result;

	if ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) != sizeof( speed ) )
	{
		return ( -1 );
	}

	if ( speed < USBSPEED_Full )
	{
		return ( FALSE );
	}

	if ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_DeviceDesc, &target->Device, sizeof( target->Device ) ) !=
		sizeof( target->Device ) )
	{
		return ( -1 );
	}

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( -1 );
	}

	input = 0;
	output = 0;
	alternate = 0;
	spanning = 0;
	selected = FALSE;
	result = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( ( selected ) && ( input ) && ( output ) )
			{
				break;
			}

			selected = ( length >= 9 ) && ( desc[2] == target->Interface.IFC_Num ) &&
				( desc[4] == 2 ) && ( desc[5] == USBCLASS_MCTP ) && ( desc[6] <= 3 ) &&
				( desc[7] == 1 ) && ( ( speed == USBSPEED_High ) || ( desc[6] >= 2 ) );
			input = 0;
			output = 0;

			if ( selected )
			{
				alternate = desc[3];
				spanning = desc[6] >= 2;
			}
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( ! ( desc[2] & 15 ) ) || ( desc[2] & 0x70 ) ||
				( desc[3] != EPATT_Type_Bulk ) )
			{
				selected = FALSE;
				continue;
			}

			maximum = desc[4] | ( desc[5] << 8 );

			if ( ( ( speed == USBSPEED_Full ) && ( maximum != 8 ) && ( maximum != 16 ) &&
				( maximum != 32 ) && ( maximum != 64 ) ) ||
				( ( speed == USBSPEED_High ) && ( maximum != 512 ) ) ||
				( ( speed >= USBSPEED_Super ) && ( maximum != 1024 ) ) )
			{
				selected = FALSE;
				continue;
			}

			if ( desc[2] & EPADR_Dir_In )
			{
				selected = ! input;
				input = desc[2];
			}
			else
			{
				selected = ! output;
				output = desc[2];
			}
		}
	}

	free( config );

	if ( ( selected ) && ( input ) && ( output ) )
	{
		target->Alternate = alternate;
		target->Protocol = 1;
		target->MCTPSpanning = spanning;
		target->Inputs[0] = input;
		target->Outputs[0] = output;
		target->InputCount = 1;
		target->OutputCount = 1;
		result = TRUE;
	}

	return ( result );
}

// --

S32
Legacy_FunctionDescriptor( const struct LegacyTarget *target, U8 *buffer, U32 minimum )
{
	U8 *config;
	const U8 *desc;
	U32 size;
	U32 offset;
	U32 length;
	S32 found;
	S32 selected;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( 0 );
	}

	found = FALSE;
	selected = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == target->Interface.IFC_Num ) && ( ! desc[3] );
		}
		else if ( ( selected ) && ( length >= minimum ) && ( length >= 3 ) && ( desc[1] == 0x24 ) && ( desc[2] == 1 ) )
		{
			memcpy( buffer, desc, minimum );

			found = TRUE;

			break;
		}
	}

	free( config );

	return ( found );
}

// --
