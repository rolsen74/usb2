
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "RTL8139.h"

// --

SEC_CODE BOOL
Controller_Start( struct PCIEthBase *base )
{
	U32 index;

	if ( ! RTL8139_Reset( base, NULL ) )
	{
		return ( FALSE );
	}

	base->RxIndex = 0;
	base->TxIndex = 0;

	WriteWord( base, RTL_IMR, 0 );

	WriteWord( base, RTL_ISR, 0xffff );

	// Reset leaves C+ disabled. Leave its command register untouched.

	base->Registers[RTL_CFG9346] = RTL_CONFIG_UNLOCK;
	base->Registers[RTL_CONFIG1] = 0;

	for( index = 0; index < ETH_ADDR_BYTES; index++ )
	{
		base->Registers[RTL_IDR + index] = base->Address[index];
	}

	base->Registers[RTL_CFG9346] = 0;

	WriteLong( base, RTL_MAR, 0xffffffffU );

	WriteLong( base, RTL_MAR + 4, 0xffffffffU );

	WriteLong( base, RTL_RBSTART, base->DMAAddress );

	for( index = 0; index < RTL_TX_SLOTS; index++ )
	{
		WriteLong( base, RTL_TSAD + 4 * index, base->DMAAddress + RTL_RX_BYTES + RTL_TX_BYTES * index );
	}

	// Select the wrapping ring. The cursor passed to the chip trails by 16 bytes.
	WriteLong( base, RTL_RCR, RTL_RX_32K | RTL_RX_DMA | RTL_RX_FIFO );

	WriteWord( base, RTL_CAPR, (U16) -RTL_CAPR_OFFSET );

	if ( ! PCIEth_EnableDMA( base ) )
	{
		return ( FALSE );
	}

	base->Registers[RTL_COMMAND] = RTL_RX_ENABLE | RTL_TX_ENABLE;

	WriteLong( base, RTL_TCR, RTL_TX_DMA );

	WriteLong( base, RTL_RCR, RTL_RX_32K | RTL_RX_DMA | RTL_RX_FIFO |
		RTL_ACCEPT_PHYSICAL | RTL_ACCEPT_MULTICAST | RTL_ACCEPT_BROADCAST );

	return ( TRUE );
}

// --
