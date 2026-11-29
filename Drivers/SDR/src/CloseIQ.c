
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
SDR_CloseIQ( struct USB2_EPResource *control, struct USB2_EPResource *bulk, U8 address, U32 requests, S32 stalled )
{
	S32 stopped;

	stopped = TRUE;

	stalled |= SDR_DrainIQ( bulk, requests );

	if ( SDR_HoldFIFO( control, TRUE ) )
	{
		stopped = FALSE;
	}

	if ( ( stalled ) && ( ! USB2_EPRes_Destall( bulk ) ) )
	{
		Printf( "Could not clear the SDR Bulk IN endpoint stall.\n" );

		stopped = FALSE;
	}

	if ( ( SDR_SetI2CGate( control, TRUE ) ) || ( ! SDR_R820T_Standby( control, address ) ) )
	{
		stopped = FALSE;
	}

	if ( SDR_SetI2CGate( control, FALSE ) )
	{
		stopped = FALSE;
	}

	if ( SDR_PowerOff( control ) )
	{
		stopped = FALSE;
	}

	USB2_EPRes_Release( bulk );

	return ( stopped );
}

// --
