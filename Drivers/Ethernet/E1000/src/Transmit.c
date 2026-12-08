
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Intel.h"

// --

SEC_CODE void
Controller_Send( struct PCIEthBase *base, U32 length )
{
	volatile struct IntelRings *rings;
	volatile struct IntelTX *desc;

	rings = (PTR) base->DMA;
	desc = &rings->TX[base->TxIndex];

	IExec->CopyMem( base->TransmitFrame, base->DMA + INTEL_TX_BUFFER, length );

	desc->Length = LE_SWAP16( length );
	desc->Command = INTEL_TX_EOP | INTEL_TX_IFCS | INTEL_TX_REPORT;
	desc->Status = 0;

	PCIEth_Barrier();

	Write( base, INTEL_TDT, ( base->TxIndex + 1 ) % INTEL_TX_COUNT );
}

// --

SEC_CODE S32
Controller_PollTransmit( struct PCIEthBase *base )
{
	volatile struct IntelRings *rings;

	U8 status;

	rings = (PTR) base->DMA;
	status = rings->TX[base->TxIndex].Status;

	if ( ! ( status & INTEL_TX_DONE ) )
	{
		return ( ETH_TX_BUSY );
	}

	PCIEth_Barrier();

	base->TxIndex = ( base->TxIndex + 1 ) % INTEL_TX_COUNT;

	return ( ( status & INTEL_TX_ERRORS ) ? ETH_TX_FAILED : ETH_TX_DONE );
}

// --
