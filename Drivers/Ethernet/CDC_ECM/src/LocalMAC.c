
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
Wired_LocalMAC( struct devUnit *unit )
{
	struct USB2_PortPath path;

	U32 hash;
	U32 index;
	U8 *address;

	// EEM and MBIM do not provide a host station address.
	address = unit->unit_DefaultAddress;
	hash = (U32) unit->unit_USBRegister->FKT_ID;
	memset( & path, 0, sizeof( path ) );

	if ( ( unit->unit_IUSB2->USB2_Attr_Get( unit->unit_USBRegister->FKT_ID,
		USB2Tag_Attr_PortPath, & path, sizeof( path ) ) == sizeof( path ) ) &&
		( path.Depth <= USB2_PORT_PATH_DEPTH ) )
	{
		hash = ( 2166136261U ^ path.Controller ) * 16777619U;
		hash = ( hash ^ path.IsPCI ) * 16777619U;

		for( index = 0; index < path.Depth; index++ )
		{
			hash = ( hash ^ path.Ports[index] ) * 16777619U;
		}
	}

	address[0] = 0x02;
	address[1] = hash >> 24;
	address[2] = hash >> 16;
	address[3] = hash >> 8;
	address[4] = hash;
	address[5] = unit->unit_USBInterface->IFC_Num;

	memcpy( unit->unit_CurrentAddress, address, 6 );

	unit->unit_ControlNeedsSetup = FALSE;

	return ( TRUE );
}

// --
