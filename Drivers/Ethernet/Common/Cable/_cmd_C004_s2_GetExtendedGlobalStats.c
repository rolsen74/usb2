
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
s2_GetExtendedGlobalStats( struct devUnit *unit, struct IOSana2Req *ioreq )
{
	struct Sana2ExtDeviceStats stats;
	struct Sana2ExtDeviceStats *output;
	struct WiredPacketStats packets;

	output = ioreq->ios2_StatData;
	stats = (struct Sana2ExtDeviceStats) { 0 };
	ioreq->ios2_WireError = 0;

	if ( ( output ) && ( output->s2xds_Length > offsetof( struct Sana2ExtDeviceStats, s2xds_PacketsReceived ) ) )
	{
		Wired_GetPacketStats( unit, & packets );

		stats.s2xds_PacketsReceived.s2q_High = packets.Received >> 32;
		stats.s2xds_PacketsReceived.s2q_Low = packets.Received;
		stats.s2xds_PacketsSent.s2q_High = packets.Sent >> 32;
		stats.s2xds_PacketsSent.s2q_Low = packets.Sent;
		stats.s2xds_BadData.s2q_High = packets.Bad >> 32;
		stats.s2xds_BadData.s2q_Low = packets.Bad;
		stats.s2xds_Overruns.s2q_High = packets.Overruns >> 32;
		stats.s2xds_Overruns.s2q_Low = packets.Overruns;
	}

	stats.s2xds_UnknownTypesReceived.s2q_High = unit->unit_UnknownTypesReceived >> 32;
	stats.s2xds_UnknownTypesReceived.s2q_Low = unit->unit_UnknownTypesReceived;
	stats.s2xds_Reconfigurations.s2q_High = unit->unit_Reconfigurations >> 32;
	stats.s2xds_Reconfigurations.s2q_Low = unit->unit_Reconfigurations;
	stats.s2xds_LastStart = unit->unit_LastStart;

	// The Ethernet driver does not maintain session timestamps.
	Sana2_GetExtendedGlobalStats( ioreq, & stats, offsetof( struct Sana2ExtDeviceStats, s2xds_LastConnected ) );

	ReplySanaRequest( unit, (PTR) ioreq );
}

// --
