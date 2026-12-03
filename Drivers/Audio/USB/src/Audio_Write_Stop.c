
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Audio_Write_Stop( struct AudioUnit *unit, S8 error )
{
	struct USB2_IORequest *ioreq;

	U32 slot;
	U32 index;

	Audio_Feedback_Stop( unit );

	if ( unit->ImplicitAddress )
	{
		Audio_ImplicitDisconnect( unit );
	}

	for( index = AUDIO_USB_REQUESTS; index; index-- )
	{
		slot = ( unit->WriteSlot + index - 1 ) % AUDIO_USB_REQUESTS;

		if ( unit->WriteBatches[slot].Owners )
		{
			ioreq = unit->Stream->IORequests[slot];

			if ( ! CheckIO( (PTR) ioreq ) )
			{
				AbortIO( (PTR) ioreq );
			}
		}
	}

	for( slot = 0; slot < AUDIO_USB_REQUESTS; slot++ )
	{
		if ( unit->WriteBatches[slot].Owners )
		{
			WaitIO( (PTR) unit->Stream->IORequests[slot] );

			Audio_Write_Account( unit, slot );
		}
	}

	unit->WritePhase = 0;

	while( unit->WriteCount )
	{
		Audio_Write_Reply( unit, error );
	}
}

// --
