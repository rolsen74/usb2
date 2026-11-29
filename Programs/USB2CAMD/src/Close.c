
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Bridge.h"

// --

void
Camd_ClosePipe( struct CamdPipe *pipe )
{
	struct USB2_IORequest *io;

	U32 index;

	for( index = 0; index < pipe->CableCount; index++ )
	{
		if ( pipe->Cables[index].Link )
		{
			ICamd->RemoveMidiLink( pipe->Cables[index].Link );
		}

		FreeVec( pipe->Cables[index].SysEx );
	}

	if ( pipe->Node )
	{
		ICamd->DeleteMidi( pipe->Node );
	}

	if ( pipe->EP )
	{
		if ( pipe->Pending )
		{
			io = pipe->EP->IORequests[0];

			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			WaitIO( (PTR) io );
		}

		USB2_EPRes_Release( pipe->EP );
	}

	FreeVec( pipe->SysEx );

	FreeVec( pipe );
}

// --

void
Camd_Close( struct CamdSession *session )
{
	struct CamdPipe *pipe;
	struct Message *message;

	if ( ! session )
	{
		return;
	}

	while( ( pipe = session->Pipes ) )
	{
		session->Pipes = pipe->Next;

		Camd_ClosePipe( pipe );
	}

	if ( session->Reg )
	{
		while( ( message = GetMsg( session->Reg->Stack_MsgPort ) ) )
		{
			ReplyMsg( message );
		}

		USB2_Reg_Unregister( session->Reg );
	}

	FreeVec( session );
}

// --
