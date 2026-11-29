
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include "SDR.h"

// --

S32
SDR_RestartIQ( struct USB2_EPResource *control, struct USB2_EPResource *bulk, U32 requests )
{
	Printf( "SDR Bulk IN stalled before the first block. Restarting once.\n" );

	SDR_DrainIQ( bulk, requests );

	if ( ( SDR_HoldFIFO( control, TRUE ) ) || ( SDR_HoldFIFO( control, FALSE ) ) ||
		( ! USB2_EPRes_Destall( bulk ) ) )
	{
		Printf( "Could not restart the SDR Bulk IN endpoint after a USB stall.\n" );

		return ( FALSE );
	}

	return ( TRUE );
}

// --
