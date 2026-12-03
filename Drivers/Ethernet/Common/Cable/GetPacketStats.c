
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

void
Wired_GetPacketStats( struct devUnit *unit, struct WiredPacketStats *stats )
{
	stats->Received = unit->unit_PacketsReceived;
	stats->Sent = unit->unit_PacketsSent;
	stats->Bad = unit->unit_BadData;
	stats->Overruns = unit->unit_Overruns;

#ifdef WIRED_SAMPLE_STATS
	WIRED_SAMPLE_STATS( unit, stats );
#endif
}

// --
