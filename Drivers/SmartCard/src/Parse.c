
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"

// --

S32
SmartCard_Parse( struct USB2_DriverMessage *msg, struct SmartCardReader *reader )
{
	struct USB2IFace *usb;
	const U8 *desc;

	U32 remaining;
	U32 length;
	U32 maximum;
	U32 exchange;
	U32 endpoints;
	U32 expected;
	U32 packet;
	U32 out_packet;
	U8 address;
	U8 type;
	S32 selected;
	S32 found;

	usb = msg->IUSB2;
	desc = (PTR) msg->ConfigDescriptors;
	selected = FALSE;
	found = FALSE;
	endpoints = 0;
	expected = 0;
	out_packet = 0;

	if ( ( ! desc ) || ( ! msg->Function ) ||
		( usb->USB2_Attr_Get( msg->Function->FKT_ID, USB2Tag_Attr_ConfigSize,
			& remaining, sizeof( remaining ) ) != sizeof( remaining ) ) )
	{
		return ( FALSE );
	}

	while( remaining >= 2 )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == msg->InterfaceDescriptor->InterfaceNumber ) &&
				( desc[3] == msg->InterfaceDescriptor->AlternateSetting );

			if ( selected )
			{
				if ( ( expected ) || ( desc[4] < 2 ) || ( desc[4] > 3 ) )
				{
					return ( FALSE );
				}

				expected = desc[4];
			}
		}
		else if ( ( selected ) && ( desc[1] == 0x21 ) )
		{
			if ( ( found ) || ( length != 54 ) || ( desc[3] != 1 ) || ( ( desc[2] ) && ( desc[2] != 0x10 ) ) || ( desc[5] & 0xf8 ) ||
				( ! desc[53] ) || ( desc[53] > (U32) desc[4] + 1 ) )
			{
				return ( FALSE );
			}

			found = TRUE;
			maximum = CCID_Read32( desc + 44 );
			reader->Protocols = CCID_Read32( desc + 6 );
			reader->Voltages = desc[5];
			reader->PINSupport = desc[52] & 3;

			reader->Descriptor.Protocols = reader->Protocols;
			reader->Descriptor.MaxIFSD = CCID_Read32( desc + 28 );
			reader->Descriptor.Mechanical = CCID_Read32( desc + 36 );
			reader->Descriptor.Revision = desc[2] | ( (U16) desc[3] << 8 );
			reader->Descriptor.LCDLayout = desc[50] | ( (U16) desc[51] << 8 );
			reader->Descriptor.VoltageSupport = reader->Voltages;
			reader->Descriptor.PINSupport = reader->PINSupport;
			reader->Descriptor.BusySlots = desc[53];
			reader->Descriptor.GetResponseCLA = desc[48];
			reader->Descriptor.EnvelopeCLA = desc[49];

			if ( ( maximum < CCID_HEADER ) || ( maximum > CCID_MAX_MESSAGE ) )
			{
				return ( FALSE );
			}

			reader->Info.MaxMessage = maximum;

			reader->Info.Features = CCID_Read32( desc + 40 );
			exchange = reader->Info.Features & 0x00070000U;

			if ( ( ! ( reader->Protocols & 3 ) ) || ( reader->Protocols & ~3U ) ||
				( ( reader->Info.Features & 0xc0 ) == 0xc0 ) ||
				( exchange && ( exchange & ( exchange - 1 ) ) ) ||
			( ( desc[2] == 0x10 ) && ( exchange >= USB2SMARTCARD_SHORT_APDU ) &&
			  ( ( ! ( reader->Info.Features & 2 ) ) || ( ! ( reader->Info.Features & 0xc0 ) ) ) ) )
			{
				return ( FALSE );
			}

			reader->Info.Vendor = msg->VendorID;
			reader->Info.Product = msg->DeviceID;
			reader->Info.Slots = (UWORD) desc[4] + 1;

			reader->Capabilities.DefaultClockKHz = CCID_Read32( desc + 10 );

			reader->Capabilities.MaximumClockKHz = CCID_Read32( desc + 14 );

			reader->Capabilities.DefaultRateBps = CCID_Read32( desc + 19 );

			reader->Capabilities.MaximumRateBps = CCID_Read32( desc + 23 );

			reader->Capabilities.ClockCount = desc[18];
			reader->Capabilities.RateCount = desc[27];

		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( ! EPADR_Dir_Number( desc[2] ) ) || ( desc[2] & 0x70 ) )
			{
				return ( FALSE );
			}

			address = desc[2];
			type = desc[3] & EPATT_Type_Mask;
			packet = desc[4] | ( (U32) ( desc[5] & 7 ) << 8 );

			if ( ( desc[3] != type ) || ( ! packet ) || ( packet > 1024 ) )
			{
				return ( FALSE );
			}

			if ( ( type == EPATT_Type_Bulk ) && ( address & EPADR_Dir_Mask ) && ( ! reader->BulkIn ) )
			{
				reader->BulkIn = address;
			}
			else if ( ( type == EPATT_Type_Bulk ) && ( ! ( address & EPADR_Dir_Mask ) ) && ( ! reader->BulkOut ) )
			{
				reader->BulkOut = address;
				out_packet = packet;
			}
			else if ( ( type == EPATT_Type_Interrupt ) && ( address & EPADR_Dir_Mask ) &&
				( ! reader->InterruptIn ) )
			{
				reader->InterruptIn = address;
			}
			else
			{
				return ( FALSE );
			}

			endpoints++;
		}

		desc += length;
		remaining -= length;
	}

	return ( ( found ) && ( ! remaining ) && ( endpoints == expected ) &&
		( reader->BulkIn ) && ( reader->BulkOut ) && ( reader->BulkIn != reader->InterruptIn ) &&
		( ( reader->Info.Features & USB2SMARTCARD_EXTENDED_APDU ) ?
		  ( reader->Info.MaxMessage >= CCID_HEADER + USB2SMARTCARD_APDU_MAX ) : ( reader->Info.MaxMessage >= out_packet ) ) );
}

// --
