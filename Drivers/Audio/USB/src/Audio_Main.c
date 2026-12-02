/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void Audio_Main( struct AudioUnit *unit )
{
struct USB2_NotifyMessage *msg;

U32 waitmask;
U32 mask;

	while( ! unit->Detached )
	{
		waitmask = unit->Register->Stack_MsgPortBit | ( 1UL << unit->BeginPort->mp_SigBit ) | SIGBREAKF_CTRL_C;

		if ( unit->Stream )
		{
			waitmask |= unit->Stream->MsgPortBit;
		}

		if ( unit->Feedback )
		{
			waitmask |= unit->Feedback->MsgPortBit;
		}

		mask = Wait( waitmask );

		if ( mask & unit->Register->Stack_MsgPortBit )
		{
			while(( msg = (PTR) GetMsg( unit->Register->Stack_MsgPort ) ))
			{
				if ( msg->nm_Command == USBNC_Detached )
				{
					ObtainSemaphore( & unit->Base->Semaphore );

					unit->Detached = TRUE;

					ReleaseSemaphore( & unit->Base->Semaphore );
				}

				ReplyMsg( (PTR) msg );
			}
		}

		if ( ( unit->Detached ) || ( mask & SIGBREAKF_CTRL_C ) )
		{
			break;
		}

		if ( ( unit->Feedback ) && ( mask & unit->Feedback->MsgPortBit ) )
		{
			Audio_Feedback_Done( unit );
		}

		if ( mask & ( 1UL << unit->BeginPort->mp_SigBit ) )
		{
			Audio_Abort( unit );
			Audio_Begin( unit );
		}

		if ( ( unit->Stream ) && ( mask & unit->Stream->MsgPortBit ) )
		{
			if ( unit->EndPoint & EPADR_Dir_Mask )
			{
				Audio_Read_Done( unit );
			}
			else
			{
				Audio_Write_Done( unit );
			}
		}
	}
}

// --
