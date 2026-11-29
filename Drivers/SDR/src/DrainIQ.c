
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include "SDR.h"

// --

S32
SDR_DrainIQ( struct USB2_EPResource *bulk, U32 requests )
{
	struct USB2_IORequest *request;

	U32 slot;
	S32 error;
	S32 stalled;

	stalled = FALSE;

	for( slot = 0; slot < requests; slot++ )
	{
		request = bulk->IORequests[slot];

		if ( ( request->io_Data ) && ( ! CheckIO( (PTR) request ) ) )
		{
			AbortIO( (PTR) request );
		}
	}

	for( slot = 0; slot < requests; slot++ )
	{
		request = bulk->IORequests[slot];

		if ( request->io_Data )
		{
			error = WaitIO( (PTR) request );

			request->io_Data = NULL;
			stalled |= ( error == USB2Err_Host_Stall );
		}
	}

	return ( stalled );
}

// --
