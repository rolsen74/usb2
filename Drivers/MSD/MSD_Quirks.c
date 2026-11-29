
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

SEC_RODATA static const struct MSDQuirk LinuxQuirks[] =
{
#include "MSD_Quirks_Linux.h"
};

SEC_RODATA static const struct MSDQuirk FreeBSDQuirks[] =
{
#include "MSD_Quirks_FreeBSD.h"
};

// --

SEC_CODE static U16
MatchQuirks( const struct MSDQuirk *table, U32 count, U16 vendor, U16 product, U16 version )
{
	const struct MSDQuirk *row;

	U32 index;
	U16 flags;

	flags = 0;

	for ( index = 0; index < count; index++ )
	{
		row = &table[index];

		if ( ( row->Vendor == vendor ) && ( row->Product == product ) &&
			( version >= row->First ) && ( version <= row->Last ) )
		{
			flags |= row->Flags;
		}
	}

	return ( flags );
}

// --

SEC_CODE U16
MSD_GetQuirks( U16 vendor, U16 product, U16 version )
{
	U16 flags;

	flags = MatchQuirks( LinuxQuirks, sizeof( LinuxQuirks ) / sizeof( LinuxQuirks[0] ), vendor, product, version );

	flags |= MatchQuirks( FreeBSDQuirks, sizeof( FreeBSDQuirks ) / sizeof( FreeBSDQuirks[0] ), vendor, product, version );

	return ( flags );
}

// --
