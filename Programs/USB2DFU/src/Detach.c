
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"

// --

BOOL
DFU_Detach( struct DFUTarget *target )
{
	if ( ! ( target->Attributes & DFU_WILL_DETACH ) )
	{
		FPrintf( ErrorOutput(), "This interface requires a host port reset. Enter DFU mode using the device's documented procedure.\n" );

		return ( FALSE );
	}

	if ( DFU_Control( target, FALSE, DFU_DETACH, target->DetachTimeout, NULL, 0, FALSE ) < 0 )
	{
		return ( FALSE );
	}

	PutStr( "DFU detach request accepted. List update-mode interfaces after the device re-enumerates.\n" );

	return ( TRUE );
}

// --
