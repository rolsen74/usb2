/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void Video_Main( struct VideoUnit *unit )
{
struct USB2_NotifyMessage *msg;

U32 waitmask;
U32 mask;
S32 notified;

	notified = FALSE;
	waitmask = unit->Register->Stack_MsgPortBit;
	waitmask |= 1UL << unit->BeginPort->mp_SigBit;
	waitmask |= 1UL << unit->StreamPort->mp_SigBit;
	waitmask |= 1UL << unit->TimerPort->mp_SigBit;
	waitmask |= SIGBREAKF_CTRL_C;

	while( ! unit->Detached )
	{
		mask = Wait( waitmask );

		if ( mask & unit->Register->Stack_MsgPortBit )
		{
			while(( msg = (PTR) GetMsg( unit->Register->Stack_MsgPort ) ))
			{
				if ( msg->nm_Command == USBNC_Detached )
				{
					notified = TRUE;
					unit->USBDetached = TRUE;
				}

				ReplyMsg( (PTR) msg );
			}
		}

		if ( ( notified ) || ( mask & SIGBREAKF_CTRL_C ) )
		{
			break;
		}

		if ( mask & ( 1UL << unit->BeginPort->mp_SigBit ) )
		{
			Video_Abort( unit );
			Video_Begin( unit );
		}

		if ( ( unit->ReadActive ) && ( unit->TimerPending ) && ( CheckIO( & unit->Timer->Request ) ) )
		{
			Video_Read_Reply( unit, VIDEO_ERR_FRAME_TIMEOUT );
		}

		// Waiting for an aborted request can consume another reply's port signal.
		Video_VC_Done( unit, FALSE );

		Video_Stream_Error_Done( unit, FALSE );

		Video_Status_Done( unit, FALSE );

		if ( unit->Stream )
		{
			Video_Read_Done( unit );
		}
	}

#ifndef USB2_QUIET
	DebugPrintF( "USB Video: %04lx:%04lx unit %lu stopped (%s)\n",
		unit->Format.VendorID, unit->Format.DeviceID, unit->UnitNr,
		notified ? "USB detach notification" : "stack stop signal" );
#endif
}

// --
