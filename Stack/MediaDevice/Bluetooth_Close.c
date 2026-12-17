
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaBluetooth.h"

// --

SEC_CODE void
MediaBluetooth_Close ( struct USB2MediaDevice * base, struct IORequest * request )
{
	struct MediaBluetooth * stream;
	struct ExecIFace *		IExec;

	IExec = base->IExec;

	IExec->ObtainSemaphore ( &base->Lock );

	stream			 = base->Bluetooth;
	request->io_Unit = NULL;

	if ( stream )
	{
		stream->Closing = TRUE;

		if ( stream->Count )
		{
			MediaBluetooth_Stop ( stream );
		}

		if ( stream->Worker )
		{
			IExec->Signal ( stream->Worker, MEDIA_BT_WAKE );
		}
	}

	// The worker owns the stream until the outstanding Bluetooth2 call returns.
	IExec->ReleaseSemaphore ( &base->Lock );
}

// --
