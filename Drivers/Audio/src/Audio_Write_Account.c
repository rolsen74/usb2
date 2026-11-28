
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
Audio_Write_Account( struct AudioUnit *unit, U32 slot )
{
	struct USB2_IORequest *ioreq;
	struct AudioWrite *write;

	U32 framesize;
	U32 actual;
	U32 bytes;
	U32 wire;

	ioreq = unit->Stream->IORequests[slot];
	write = unit->WriteOwners[slot];
	bytes = unit->WriteBytes[slot];
	framesize = AudioPCM_FrameBytes( & unit->Format );
	wire = unit->WriteWireBytes[slot];
	actual = MIN( ioreq->io_Actual, wire );

	if ( ( actual == wire ) && ( ! ioreq->io_Error ) )
	{
		actual = bytes;
	}
	else if ( ( wire ) && ( wire != bytes ) )
	{
		actual = (U64) actual * bytes / wire;
	}

	write->Done += bytes;
	write->Actual += actual - actual % framesize;
	write->GapUS += MIN( ioreq->io_Offset, ~0U - write->GapUS );
	unit->WriteOwners[slot] = NULL;
}

// --
