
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
SDR_ReceiverDetached( struct USB2_Register *reg )
{
	struct USB2_NotifyMessage *msg;

	S32 detached;

	detached = FALSE;

	while(( msg = (PTR) GetMsg( reg->Stack_MsgPort ) ))
	{
		if ( msg->nm_Command == USBNC_Detached )
		{
			detached = TRUE;
		}

		ReplyMsg( (PTR) msg );
	}

	return ( detached );
}

// --
