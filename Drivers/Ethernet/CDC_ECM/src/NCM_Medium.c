
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_GET_EXTENDED_CAPABILITIES 0x8d
#define NCM_GET_EXTENDED_FEATURE 0x8e
#define NCM_SET_EXTENDED_FEATURE 0x8f
#define NCM_MEDIUM_SELECTOR 0x0100

// --

void
NCM_UpdateMedium( struct devUnit *unit, const U8 *medium )
{
	U64 bps;
	U32 speed;

	speed = CDC_Get32( medium + 2 );
	unit->unit_ECMLink = speed != 0;
	unit->unit_NCMLinkBPS = 0;

	if ( ( medium[0] == 1 ) && ( speed != 0xffffffffU ) )
	{
		bps = (U64) speed * 1000;
		unit->unit_NCMLinkBPS = ( bps > 0xffffffffU ) ? 0xffffffffU : (U32) bps;
	}
}

// --

static S32
NCM_FindMedium( const U8 *descriptors, U16 length )
{
	U32 offset;
	U32 size;
	S32 medium;

	offset = 5;
	medium = -1;

	while( length - offset >= 4 )
	{
		size = descriptors[offset];

		if ( ( size < 4 ) || ( size > length - offset ) )
		{
			return ( -1 );
		}

		if ( ( size == 14 ) && ( descriptors[offset + 1] == 0x24 ) &&
			( descriptors[offset + 2] == 0x1e ) && ( descriptors[offset + 3] == 1 ) &&
			( descriptors[offset + 4] <= 1 ) && ( descriptors[offset + 5] & 1 ) )
		{
			if ( medium >= 0 )
			{
				return ( -1 );
			}

			medium = descriptors[offset + 4];
		}

		offset += size;
	}

	return ( offset == length ? medium : -1 );
}

// --

void
NCM_ConfigureMedium( struct devUnit *unit )
{
	U8 header[5];
	U8 medium[10];
	U8 *descriptors;
	U16 interface;
	U16 length;
	S32 type;

	if ( ! unit->unit_ECMNotify )
	{
		return;
	}

	interface = unit->unit_USBInterface->IFC_Num;

	if ( ( Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_CAPABILITIES, 0, interface, header, sizeof( header ) ) ) ||
		( header[0] != sizeof( header ) ) || ( header[1] != 0x24 ) || ( header[2] != 0x1d ) )
	{
		return;
	}

	length = CDC_Get16( header + 3 );

	if ( length < sizeof( header ) + 14 )
	{
		return;
	}

	descriptors = IExec->AllocVecTags( length, TAG_END );

	if ( ! descriptors )
	{
		return;
	}

	type = -1;

	if ( ( ! Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_CAPABILITIES, 0, interface, descriptors, length ) ) &&
		( ! memcmp( header, descriptors, sizeof( header ) ) ) )
	{
		type = NCM_FindMedium( descriptors, length );
	}

	IExec->FreeVec( descriptors );

	if ( type < 0 )
	{
		return;
	}

	interface |= NCM_MEDIUM_SELECTOR;

	if ( ( Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_FEATURE, 0, interface, medium, sizeof( medium ) ) ) ||
		( medium[0] != type ) )
	{
		return;
	}

	if ( ! ( medium[1] & 1 ) )
	{
		// Avoid changing the link configuration of a disabled medium.
		if ( ! CDC_Get32( medium + 2 ) )
		{
			return;
		}

		medium[1] = 1;

		if ( Wired_ControlRequest( unit, 0x21, NCM_SET_EXTENDED_FEATURE, 0, interface, medium, sizeof( medium ) ) )
		{
			return;
		}
	}

	if ( ( ! Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_FEATURE, 1, interface, medium, sizeof( medium ) ) ) &&
		( medium[0] == type ) && ( medium[1] & 1 ) )
	{
		NCM_UpdateMedium( unit, medium );
	}
}

// --
