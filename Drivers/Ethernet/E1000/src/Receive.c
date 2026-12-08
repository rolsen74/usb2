
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Intel.h"

// --

SEC_CODE S32
Controller_Receive( struct PCIEthBase *base )
{
	volatile struct IntelRings *rings;
	volatile struct IntelRX *desc;

	U32 index;
	U32 length;
	U8 status;
	S32 result;

	if ( Read( base, INTEL_ICR ) & INTEL_ICR_RXO )
	{
		base->Stats.Overruns++;
	}

	rings = (PTR) base->DMA;
	index = base->RxIndex;
	desc = &rings->RX[index];
	status = desc->Status;

	if ( ! ( status & INTEL_RX_DONE ) )
	{
		return ( ETH_RX_EMPTY );
	}

	PCIEth_Barrier();

	length = LE_SWAP16( desc->Length );
	result = ETH_RX_BAD;

	if ( ( status & INTEL_RX_EOP ) && ( ! ( desc->Errors & INTEL_RX_FRAME_ERRORS ) ) &&
		( length >= ETH_HEADER_BYTES ) && ( length <= ETH_FRAME_BYTES ) )
	{
		IExec->CopyMem( base->DMA + INTEL_RX_BUFFERS + index * INTEL_BUFFER_BYTES, base->ReceiveFrame, length );

		result = length;
	}

	desc->Status = 0;
	base->RxIndex = ( index + 1 ) % INTEL_RX_COUNT;

	PCIEth_Barrier();

	Write( base, INTEL_RDT, index );

	return ( result );
}

// --
