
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
ECM_RefreshFilter( struct devUnit *unit )
{
	if ( ( ! unit->unit_ECMFilterRestoreTries ) ||
		( __atomic_load_n( & unit->unit_Promiscuous, __ATOMIC_RELAXED ) ) || ( CDC_PowerPaused( unit ) ) )
	{
		return;
	}

	unit->unit_ECMFilterRestoreTries--;

	if ( ( ECM_PrepareMulticast( unit ) ) && ( unit->unit_ECMRestoreMulticastList ) )
	{
		ECM_UpdateMulticast( unit );
	}
}

// --

void
ECM_ShutdownFilter( struct devUnit *unit )
{
	if ( CDC_HAS_PACKET_FILTER( unit ) )
	{
		__atomic_store_n( & unit->unit_Promiscuous, FALSE, __ATOMIC_RELAXED );

		ECM_SetPacketFilter( unit, ECM_FILTER_ALL_MULTICAST );
	}
}

// --

S32
ECM_EnablePromiscuous( struct devUnit *unit )
{
	if ( ( ! unit->unit_Running ) || ( unit->unit_ControlNeedsSetup ) )
	{
		return ( FALSE );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		return ( RNDIS_EnablePromiscuous( unit ) );
	}

	unit->unit_ECMAllMulticast = FALSE;
	unit->unit_ECMFilterRestoreTries = ECM_FILTER_RESTORE_TRIES;
	unit->unit_ECMRestoreMulticastList = TRUE;

	if ( ! ECM_SetPacketFilter( unit, ECM_FILTER_PROMISCUOUS ) )
	{
		ECM_RefreshFilter( unit );

		return ( FALSE );
	}

	__atomic_store_n( & unit->unit_Promiscuous, TRUE, __ATOMIC_RELAXED );

	return ( TRUE );
}

// --
