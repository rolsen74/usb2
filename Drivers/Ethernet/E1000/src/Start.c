
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Intel.h"

// --

SEC_CODE BOOL
Controller_Start( struct PCIEthBase *base )
{
	volatile struct IntelRings *rings;

	U32 index;
	U32 control;
	U32 low;
	U32 high;

	rings = (PTR) base->DMA;
	base->RxIndex = 0;
	base->TxIndex = 0;

	for( index = 0; index < INTEL_RX_COUNT; index++ )
	{
		rings->RX[index].AddressLow = LE_SWAP32( base->DMAAddress + INTEL_RX_BUFFERS +
			index * INTEL_BUFFER_BYTES );
		rings->RX[index].AddressHigh = 0;
		rings->RX[index].Status = 0;
	}

	for( index = 0; index < INTEL_TX_COUNT; index++ )
	{
		rings->TX[index].AddressLow = LE_SWAP32( base->DMAAddress + INTEL_TX_BUFFER );
		rings->TX[index].AddressHigh = 0;
		rings->TX[index].ChecksumOffset = 0;
		rings->TX[index].ChecksumStart = 0;
		rings->TX[index].Special = 0;
		rings->TX[index].Status = 0;
	}

	low = (U32) base->Address[0] | ( (U32) base->Address[1] << 8 ) |
		( (U32) base->Address[2] << 16 ) | ( (U32) base->Address[3] << 24 );
	high = (U32) base->Address[4] | ( (U32) base->Address[5] << 8 );

	Write( base, INTEL_RAL, low );

	Write( base, INTEL_RAH, high | INTEL_RAH_VALID );

	control = Read( base, INTEL_CTRL );

	Write( base, INTEL_CTRL, control | INTEL_CTRL_SLU );

	Write( base, INTEL_RDBAH, 0 );

	Write( base, INTEL_RDBAL, base->DMAAddress );

	Write( base, INTEL_RDLEN, sizeof( rings->RX ) );

	Write( base, INTEL_RDH, 0 );

	Write( base, INTEL_RDT, INTEL_RX_COUNT - 1 );

	Write( base, INTEL_TDBAH, 0 );

	Write( base, INTEL_TDBAL, base->DMAAddress + offsetof( struct IntelRings, TX ) );

	Write( base, INTEL_TDLEN, sizeof( rings->TX ) );

	Write( base, INTEL_TDH, 0 );

	Write( base, INTEL_TDT, 0 );

#ifdef INTEL_ENABLE_DESCRIPTOR_QUEUES
	// The 82574L has explicit queue-enable bits for the legacy rings.
	Write( base, INTEL_RXDCTL, INTEL_RX_QUEUE_ENABLE );

	Write( base, INTEL_TXDCTL, INTEL_TX_QUEUE_ENABLE );
#endif

	Write( base, INTEL_TIPG, INTEL_TIPG_IPGT | INTEL_TIPG_IPGR1 | INTEL_TIPG_IPGR2 );

	PCIEth_Barrier();

	if ( ! PCIEth_EnableDMA( base ) )
	{
		return ( FALSE );
	}

	Write( base, INTEL_TCTL, INTEL_TCTL_ENABLE | INTEL_TCTL_PAD | INTEL_TCTL_COLLISION );

	Write( base, INTEL_RCTL, INTEL_RCTL_ENABLE | INTEL_RCTL_MULTICAST |
		INTEL_RCTL_BROADCAST | INTEL_RCTL_STRIP_CRC );

	return ( TRUE );
}

// --
