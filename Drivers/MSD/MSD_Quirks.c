
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "MSD.h"

// --

struct MSDQuirk
{
	U16 Vendor;
	U16 Product;
	U16 First;
	U16 Last;
	U16 Flags;
};


SEC_RODATA static const struct MSDQuirk BuiltInQuirks[] =
{
#include "MSD_Quirks_Linux.h"
#include "MSD_Quirks_FreeBSD.h"
};

#define QUIRK_COUNT ( sizeof( BuiltInQuirks ) / sizeof( BuiltInQuirks[0] ) )

_Static_assert( USB2_MSD_QUIRK_MASK <= 0xff, "Quirk flags must fit in one byte" );

// --

SEC_CODE static U32
FindModel( U16 vendor, U16 product )
{
	U32 index;

	for ( index = 0; index < QUIRK_COUNT; index++ )
	{
		if ( ( BuiltInQuirks[index].Vendor == vendor ) && ( BuiltInQuirks[index].Product == product ) )
		{
			break;
		}
	}

	return ( index );
}

// --

SEC_CODE U16
MSD_GetQuirks( struct USBBase *usbbase, U16 vendor, U16 product, U16 version )
{
	const struct MSDQuirk *row;

	U32 model;
	U32 index;
	U16 flags;
	U16 edit;

	model = FindModel( vendor, product );

	if ( model == QUIRK_COUNT )
	{
		return ( 0 );
	}

	flags = 0;

	for ( index = model; index < QUIRK_COUNT; index++ )
	{
		row = &BuiltInQuirks[index];

		if ( ( row->Vendor == vendor ) && ( row->Product == product ) &&
			( version >= row->First ) && ( version <= row->Last ) )
		{
			flags |= row->Flags;
		}
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_DevicePrefsLock );

	edit = usbbase->usb_MSDQuirkOverrides ? usbbase->usb_MSDQuirkOverrides[model] : 0;

	SEMAPHORE_RELEASE( &usbbase->usb_DevicePrefsLock );

	return ( ( flags & ~( edit >> 8 ) ) | ( edit & 0xff ) );
}

// --

SEC_CODE U32
MSD_QuirkSnapshot( struct USBBase *usbbase, PTR buffer, U32 capacity )
{
	const struct MSDQuirk *row;
	struct USB2_MSDQuirkRule rule;

	U8 *out;
	U32 index;
	U32 count;
	U32 model;
	U16 edit;

	out = buffer;
	count = MIN( QUIRK_COUNT, capacity / sizeof( rule ) );

	if ( out )
	{
		SEMAPHORE_OBTAIN( &usbbase->usb_DevicePrefsLock );

		for ( index = 0; index < count; index++ )
		{
			row = &BuiltInQuirks[index];
			edit = 0;

			if ( usbbase->usb_MSDQuirkOverrides )
			{
				model = FindModel( row->Vendor, row->Product );

				edit = usbbase->usb_MSDQuirkOverrides[model];
			}

			rule.Override.VendorID = row->Vendor;
			rule.Override.ProductID = row->Product;
			rule.Override.Mask = edit >> 8;
			rule.Override.Flags = edit & 0xff;
			rule.FirstVersion = row->First;
			rule.LastVersion = row->Last;
			rule.BuiltIn = row->Flags;
			rule.Reserved = 0;

			MEM_COPY( &rule, out, sizeof( rule ) );

			out += sizeof( rule );
		}

		SEMAPHORE_RELEASE( &usbbase->usb_DevicePrefsLock );
	}

	return ( QUIRK_COUNT * sizeof( rule ) );
}

// --

SEC_CODE U32
MSD_SetQuirkOverrides( struct USBBase *usbbase, const struct USB2_MSDQuirkOverride *edits, U32 bytes )
{
	struct USB2_MSDQuirkOverride edit;

	U32 models[QUIRK_COUNT];
	U16 values[QUIRK_COUNT];
	U32 index;
	U32 count;
	U32 result;

	count = bytes / sizeof( edit );

	if ( ( ! count ) || ( count > QUIRK_COUNT ) || ( bytes % sizeof( edit ) ) )
	{
		return ( 0 );
	}

	for ( index = 0; index < count; index++ )
	{
		MEM_COPY( (PTR) &edits[index], &edit, sizeof( edit ) );

		models[index] = FindModel( edit.VendorID, edit.ProductID );

		if ( ( models[index] == QUIRK_COUNT ) || ( edit.Mask & ~USB2_MSD_QUIRK_MASK ) ||
			( edit.Flags & ~edit.Mask ) )
		{
			return ( 0 );
		}

		values[index] = ( edit.Mask << 8 ) | edit.Flags;
	}

	result = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_DevicePrefsLock );

	if ( ! usbbase->usb_MSDQuirkOverrides )
	{
		usbbase->usb_MSDQuirkOverrides = MEM_ALLOCVEC( QUIRK_COUNT * sizeof( U16 ), TRUE );
	}

	if ( usbbase->usb_MSDQuirkOverrides )
	{
		for ( index = 0; index < count; index++ )
		{
			usbbase->usb_MSDQuirkOverrides[models[index]] = values[index];
		}

		result = bytes;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_DevicePrefsLock );

	return ( result );
}

// --
