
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
Controller_Probe( struct PCIEthBase *base, struct DOSIFace *dos )
{
	U32 index;

	if ( ( ! PCIEth_MapBAR( base, 1, 0x100 ) ) || ( ! RTL8139_Reset( base, dos ) ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < ETH_ADDR_BYTES; index++ )
	{
		base->FactoryAddress[index] = base->Registers[RTL_IDR + index];
	}

	return ( ( PCIEth_ValidAddress( base->FactoryAddress ) ) &&
		( PCIEth_AllocateDMA( base, RTL_DMA_BYTES ) ) );
}

// --
