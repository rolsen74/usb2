
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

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

void
NCM_ConfigureMedium( struct devUnit *unit, U8 type )
{
	U8 medium[10];
	U16 interface;

	if ( ! unit->unit_ECMNotify )
	{
		return;
	}

	interface = unit->unit_USBInterface->IFC_Num | NCM_MEDIUM_SELECTOR;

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
