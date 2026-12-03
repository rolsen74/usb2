
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

enum ECMPacketStatistic
{
	ECM_RX_OK,
	ECM_TX_OK,
	ECM_RX_ERRORS,
	ECM_RX_DROPS
};

enum ECMStatisticSelector
{
	ECM_STAT_XMIT_OK = 0x01,
	ECM_STAT_RCV_OK = 0x02,
	ECM_STAT_RCV_ERROR = 0x04,
	ECM_STAT_RCV_NO_BUFFER = 0x05,
	ECM_STAT_RCV_CRC_ERROR = 0x12,
	ECM_STAT_RCV_OVERRUN = 0x19
};

// --

static void
StartCounter( struct devUnit *unit, struct ECMStatistic *counter, U8 selector, U8 fallback, U64 software )
{
	S32 error;

	counter->Selector = 0;
	counter->Software = software;

	error = ECM_ReadStatistic( unit, selector, & counter->Previous );

	if ( ( error == IOERR_NOCMD ) && ( fallback ) )
	{
		selector = fallback;

		error = ECM_ReadStatistic( unit, selector, & counter->Previous );
	}

	if ( ! error )
	{
		counter->Selector = selector;
	}
}

// --

void
ECM_StartStats( struct devUnit *unit, S32 reset )
{
	struct ECMStatistic *rx;
	struct ECMStatistic *tx;

	if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_ECM ) || ( ! unit->unit_ECMStatistics ) )
	{
		return;
	}

	rx = & unit->unit_ECMPacketStats[ECM_RX_OK];
	tx = & unit->unit_ECMPacketStats[ECM_TX_OK];

	if ( reset )
	{
		memset( unit->unit_ECMPacketStats, 0, sizeof( unit->unit_ECMPacketStats ) );
	}
	else
	{
		rx->Total += unit->unit_PacketsReceived - rx->Software;
		tx->Total += unit->unit_PacketsSent - tx->Software;
	}

	StartCounter( unit, rx, ECM_STAT_RCV_OK, 0, unit->unit_PacketsReceived );

	StartCounter( unit, tx, ECM_STAT_XMIT_OK, 0, unit->unit_PacketsSent );

	StartCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_ERRORS],
		ECM_STAT_RCV_ERROR, ECM_STAT_RCV_CRC_ERROR, unit->unit_BadData );

	StartCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_DROPS],
		ECM_STAT_RCV_NO_BUFFER, ECM_STAT_RCV_OVERRUN, unit->unit_Overruns );
}

// --

static U64
ReadCounter( struct devUnit *unit, struct ECMStatistic *counter, U64 software, S32 sample )
{
	U32 current;

	if ( ( sample ) && ( counter->Selector ) )
	{
		if ( ECM_ReadStatistic( unit, counter->Selector, & current ) )
		{
			// Continue with the host delta from the last successful sample.
			counter->Selector = 0;
		}
		else
		{
			counter->Total += (U32) ( current - counter->Previous );
			counter->Previous = current;
			counter->Software = software;
		}
	}

	return ( counter->Total + software - counter->Software );
}

// --

void
ECM_StopStats( struct devUnit *unit )
{
	if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_ECM ) || ( ! unit->unit_ECMStatistics ) )
	{
		return;
	}

	ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_OK], unit->unit_PacketsReceived, TRUE );

	ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_TX_OK], unit->unit_PacketsSent, TRUE );

	ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_ERRORS], unit->unit_BadData, TRUE );

	ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_DROPS], unit->unit_Overruns, TRUE );
}

// --

void
ECM_SampleStats( struct devUnit *unit, struct WiredPacketStats *stats )
{
	if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_ECM ) || ( ! unit->unit_ECMStatistics ) )
	{
		return;
	}

	stats->Received = ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_OK], stats->Received, unit->unit_Online );

	stats->Sent = ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_TX_OK], stats->Sent, unit->unit_Online );

	// ECM reports receive errors before USB delivery. Host framing errors are separate.
	ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_ERRORS], stats->Bad, unit->unit_Online );

	stats->Bad += unit->unit_ECMPacketStats[ECM_RX_ERRORS].Total;

	ReadCounter( unit, & unit->unit_ECMPacketStats[ECM_RX_DROPS], stats->Overruns, unit->unit_Online );

	stats->Overruns += unit->unit_ECMPacketStats[ECM_RX_DROPS].Total;
}

// --
