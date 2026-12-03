
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

S32
_usb_Bulk_IO( struct USB_Struct *us, struct USB2_EPResource *resource )
{
	struct USB2_IORequest *io;
	struct CommandMessage *request;

	U32 wait;
	U32 signals;

	io = resource->IORequests[0];
	request = us->us_ActiveRequest;
	wait = resource->MsgPortBit | us->us_Register->Stack_MsgPortBit |
		SIGBREAKF_CTRL_D | SIGBREAKF_CTRL_C;

	if ( ( request ) && ( __atomic_load_n( &request->cm_Cancelled, __ATOMIC_RELAXED ) ) )
	{
		io->io_Actual = 0;
		io->io_Error = IOERR_ABORTED;
		return ( FALSE );
	}

	us->us_BulkSubmitted = TRUE;

	SendIO( (PTR) io );

	while ( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( wait );

		_usb_Loop_Stack( us );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			us->us_Detached = TRUE;
		}

		if ( ( us->us_Detached ) || ( ( request ) && ( __atomic_load_n( &request->cm_Cancelled, __ATOMIC_RELAXED ) ) ) )
		{
			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	WaitIO( (PTR) io );

	return ( ( ! io->io_Error ) && ( ! us->us_Detached ) );
}

// --
