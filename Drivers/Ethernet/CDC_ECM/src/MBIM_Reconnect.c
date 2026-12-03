
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

// --

S32
MBIM_Reconnect( struct devUnit *unit )
{
	struct USB2_IORequest *io;

	const U8 *event;

	if ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM )
	{
		return ( TRUE );
	}

	if ( ( ! unit->unit_MBIMOpened ) || ( ! unit->unit_ECMNotify ) )
	{
		return ( FALSE );
	}

	// The command exchange uses the same interrupt request as the link poll.
	if ( unit->unit_ECMPending )
	{
		io = unit->unit_ECMNotify->IORequests[0];

		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			IExec->AbortIO( (PTR) io );
		}

		unit->unit_ECMPending = FALSE;

		if ( ( ! IExec->WaitIO( (PTR) io ) ) && ( io->io_Actual >= 8 ) )
		{
			event = unit->unit_ECMNotify->Buffers[0];

			if ( ( CDC_Get32( event ) == 0x01a1 ) &&
				( CDC_Get32( event + 4 ) == unit->unit_USBInterface->IFC_Num ) )
			{
				MBIM_Status( unit );
			}
		}
	}

	if ( unit->unit_ECMLink )
	{
		return ( TRUE );
	}

	if ( ! MBIM_ActivateSession( unit ) )
	{
		return ( FALSE );
	}

	MBIM_Publish( unit );

	return ( TRUE );
}

// --
