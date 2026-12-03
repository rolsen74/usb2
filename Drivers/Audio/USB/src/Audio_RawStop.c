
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
Audio_RawStop( struct AudioUnit *unit, S32 error )
{
	struct USB2_IORequest *ioreq;
	struct IOStdReq *client;

	client = unit->RawActive;

	if ( ! client )
	{
		return;
	}

	ioreq = unit->Stream->IORequests[0];

	if ( ! CheckIO( (PTR) ioreq ) )
	{
		AbortIO( (PTR) ioreq );
	}

	WaitIO( (PTR) ioreq );

	Audio_Feedback_Stop( unit );

	ObtainSemaphore( &unit->Base->Semaphore );

	unit->RawActive = NULL;
	client->io_Error = ( client->io_Flags & AUDIO_IO_ABORT ) ? IOERR_ABORTED : error;
	client->io_Actual = 0;

	ReplyMsg( (PTR) client );

	ReleaseSemaphore( &unit->Base->Semaphore );
}

// --
