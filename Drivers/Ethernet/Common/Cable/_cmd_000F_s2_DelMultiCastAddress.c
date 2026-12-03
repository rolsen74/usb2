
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
s2_DelMultiCastAddress( struct devUnit *unit, struct IOSana2Req *ioreq )
{
	Wired_SetMulticast( unit, ioreq, FALSE );

	ReplySanaRequest( unit, (PTR) ioreq );
}

// --
