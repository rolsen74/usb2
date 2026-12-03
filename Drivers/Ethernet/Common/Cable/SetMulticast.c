
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "Commands.h"

// --

void
Wired_SetMulticast( struct devUnit *unit, struct IOSana2Req *ioreq, S32 range )
{
#ifdef WIRED_PREPARE_MULTICAST
	if ( ! WIRED_PREPARE_MULTICAST( unit ) )
	{
		ioreq->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
		ioreq->ios2_WireError = S2WERR_GENERIC_ERROR;

		return;
	}
#endif

	if ( range )
	{
		Sana2_MulticastRange( & unit->unit_MulticastRanges, ioreq );
	}
	else
	{
		Sana2_MulticastAddress( & unit->unit_MultiCastList, ioreq, S2WERR_GENERIC_ERROR );
	}

#ifdef WIRED_UPDATE_MULTICAST
	WIRED_UPDATE_MULTICAST( unit );
#endif
}

// --
