
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "RTL8139.h"

// --

SEC_CODE void
Controller_Send( struct PCIEthBase *base, U32 length )
{
	IExec->CopyMem( base->TransmitFrame, base->DMA + RTL_RX_BYTES + RTL_TX_BYTES * base->TxIndex, length );

	PCIEth_Barrier();

	WriteLong( base, RTL_TSD + 4 * base->TxIndex, length | RTL_TX_THRESHOLD );
}

// --

SEC_CODE S32
Controller_PollTransmit( struct PCIEthBase *base )
{
	U32 status;

	status = ReadLong( base, RTL_TSD + 4 * base->TxIndex );

	if ( ! ( status & RTL_TX_HOST ) )
	{
		return ( ETH_TX_BUSY );
	}

	PCIEth_Barrier();

	base->TxIndex = ( base->TxIndex + 1 ) % RTL_TX_SLOTS;

	if ( ( status & RTL_TX_OK ) && ( ! ( status & RTL_TX_ERRORS ) ) )
	{
		return ( ETH_TX_DONE );
	}

	return ( ETH_TX_FAILED );
}

// --
