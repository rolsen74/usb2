
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define ECM_MAX_MULTICAST_FILTERS ( 65535 / 6 )

// --

S32
ECM_PrepareMulticast( struct devUnit *unit )
{
	if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_ECM ) || ( unit->unit_ECMAllMulticast ) ||
		( __atomic_load_n( & unit->unit_Promiscuous, __ATOMIC_RELAXED ) ) )
	{
		return ( TRUE );
	}

	// A replacement table can fail. Receive all multicast before changing the software list.
	if ( ! ECM_SetPacketFilter( unit, ECM_FILTER_ALL_MULTICAST ) )
	{
		return ( FALSE );
	}

	unit->unit_ECMAllMulticast = TRUE;
	unit->unit_ECMFilterRestoreTries = 0;

	return ( TRUE );
}

// --

void
ECM_UpdateMulticast( struct devUnit *unit )
{
	U8 *addresses;
	U32 capacity;
	U32 size;
	S32 single;
	S32 range;
	S32 result;

	if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_ECM ) ||
		( __atomic_load_n( & unit->unit_Promiscuous, __ATOMIC_RELAXED ) ) )
	{
		return;
	}

	unit->unit_ECMRestoreMulticastList = FALSE;
	capacity = unit->unit_ECMMulticastFilters & 0x7fff;

	if ( ! capacity )
	{
		return;
	}

	if ( capacity > ECM_MAX_MULTICAST_FILTERS )
	{
		capacity = ECM_MAX_MULTICAST_FILTERS;
	}

	single = Sana2_MulticastAddresses( & unit->unit_MultiCastList, NULL, capacity );

	if ( single < 0 )
	{
		return;
	}

	range = Sana2_MulticastAddresses( & unit->unit_MulticastRanges, NULL, capacity - single );

	if ( range < 0 )
	{
		return;
	}

	size = ( single + range ) * 6;
	addresses = NULL;

	if ( size )
	{
		addresses = IExec->AllocVecTags( size, TAG_END );

		if ( ! addresses )
		{
			return;
		}

		Sana2_MulticastAddresses( & unit->unit_MultiCastList, addresses, single );

		Sana2_MulticastAddresses( & unit->unit_MulticastRanges, addresses + single * 6, range );
	}

	result = Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x40, single + range, unit->unit_USBInterface->IFC_Num, addresses, size );

	if ( addresses )
	{
		IExec->FreeVec( addresses );
	}

	if ( ! result )
	{
		// Treat an uncertain packet-filter change as narrow before the next list update.
		unit->unit_ECMAllMulticast = FALSE;

		if ( ( ! ECM_SetPacketFilter( unit, ECM_FILTER_LIST_MULTICAST ) ) && ( ! ECM_PrepareMulticast( unit ) ) )
		{
			unit->unit_ECMFilterRestoreTries = ECM_FILTER_RESTORE_TRIES;
		}
	}
}

// --
