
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
Wired_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size )
{
	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		return ( RNDIS_DecodeRX( unit, buffer, size ) );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_EEM )
	{
		return ( EEM_DecodeRX( unit, buffer, size ) );
	}

	if ( unit->unit_NCMExtended )
	{
		return ( NCM_DecodeExtendedRX( unit, buffer, size ) );
	}

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) )
	{
		return ( NCM_DecodeRX( unit, buffer, size ) );
	}

	if ( ! size )
	{
		return ( TRUE );
	}

	if ( ( size < 14 ) || ( size > ETHERNET_MTU ) )
	{
		return ( FALSE );
	}

	ReadPacket( unit, buffer, size );

	return ( TRUE );
}

// --
