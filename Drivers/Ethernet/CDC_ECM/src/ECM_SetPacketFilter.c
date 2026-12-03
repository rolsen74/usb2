
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
ECM_SetPacketFilter( struct devUnit *unit, U16 filter )
{
	return ( ! Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x43, filter, unit->unit_USBInterface->IFC_Num, NULL, 0 ) );
}

// --
