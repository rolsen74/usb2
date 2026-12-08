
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
Controller_Probe( struct PCIEthBase *base, struct DOSIFace *dos )
{
	U32 low;
	U32 high;
	U32 attempt;

	if ( ! PCIEth_MapBAR( base, 0, INTEL_RAH + 4 ) )
	{
		return ( FALSE );
	}

	Write( base, INTEL_IMC, 0xffffffffU );

	Write( base, INTEL_RCTL, 0 );

	Write( base, INTEL_TCTL, 0 );

	low = Read( base, INTEL_CTRL );

	Write( base, INTEL_CTRL, low | INTEL_CTRL_RESET );

	for( attempt = 0; attempt < 5; attempt++ )
	{
		dos->Delay( 1 );

		if ( ! ( Read( base, INTEL_CTRL ) & INTEL_CTRL_RESET ) )
		{
			break;
		}
	}

	if ( attempt == 5 )
	{
		return ( FALSE );
	}

	Write( base, INTEL_IMC, 0xffffffffU );

	(void) Read( base, INTEL_ICR );

	low = Read( base, INTEL_RAL );

	high = Read( base, INTEL_RAH );

	base->FactoryAddress[0] = low;
	base->FactoryAddress[1] = low >> 8;
	base->FactoryAddress[2] = low >> 16;
	base->FactoryAddress[3] = low >> 24;
	base->FactoryAddress[4] = high;
	base->FactoryAddress[5] = high >> 8;

	return ( ( PCIEth_ValidAddress( base->FactoryAddress ) ) &&
		( PCIEth_AllocateDMA( base, INTEL_DMA_BYTES ) ) );
}

// --
