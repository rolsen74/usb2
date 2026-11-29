
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <exec/io.h>
#include <proto/exec.h>
#include "Playback.h"

// --

S32
SDR_ClosePlayback( struct SDRPlayback *play )
{
	struct IOStdReq *request;

	U32 slot;
	U32 index;
	S32 result;
	S32 error;

	result = TRUE;

	for( index = 0; index < play->Pending; index++ )
	{
		slot = ( play->Head + index ) % ( play->Depth + 1 );
		request = play->Slots[slot].Request;

		if ( ! CheckIO( (PTR) request ) )
		{
			play->Slots[slot].Aborted = TRUE;

			AbortIO( (PTR) request );
		}
	}

	for( index = 0; index < play->Pending; index++ )
	{
		slot = ( play->Head + index ) % ( play->Depth + 1 );
		request = play->Slots[slot].Request;

		error = WaitIO( (PTR) request );

		if ( ( ! play->Slots[slot].Aborted ) || ( error != IOERR_ABORTED ) )
		{
			if ( ! SDR_AccountPlayback( play, request, error ) )
			{
				result = FALSE;
			}
		}
	}

	if ( play->Opened )
	{
		CloseDevice( (PTR) play->Slots[0].Request );
	}

	for( slot = 0; slot < SDR_PLAYBACK_SLOTS; slot++ )
	{
		FreeVec( play->Slots[slot].Buffer );

		FreeSysObject( ASOT_IOREQUEST, play->Slots[slot].Request );
	}

	FreeSysObject( ASOT_PORT, play->Port );

	FreeVec( play->Staging );

	return ( result );
}

// --
