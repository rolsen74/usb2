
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
ECM_ReadStatistic( struct devUnit *unit, U16 selector, U32 *value )
{
	U8 data[4];
	S32 error;

	if ( ( ! selector ) || ( selector > 0x1d ) || ( ! ( unit->unit_ECMStatistics & ( 1U << ( selector - 1 ) ) ) ) )
	{
		return ( IOERR_NOCMD );
	}

	error = Wired_ControlRequest( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x44, selector, unit->unit_USBInterface->IFC_Num, data, sizeof( data ) );

	if ( ! error )
	{
		*value = CDC_Get32( data );
	}

	return ( error );
}

// --
