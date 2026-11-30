
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

U32
Wired_FrameTX( struct devUnit *unit, U8 *buffer, U32 length )
{
	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		return ( RNDIS_FrameTX( unit, buffer, length ) );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_EEM )
	{
		return ( EEM_FrameTX( unit, buffer, length ) );
	}

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) )
	{
		return ( NCM_FrameTX( unit, buffer, length ) );
	}

	return ( length );
}

// --
