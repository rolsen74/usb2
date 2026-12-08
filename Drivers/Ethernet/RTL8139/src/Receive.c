
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "RTL8139.h"

// --

SEC_CODE S32
Controller_Receive( struct PCIEthBase *base )
{
	U32 index;
	U32 header;
	U32 length;
	U32 first;
	S32 result;
	U16 irq;

	irq = ReadWord( base, RTL_ISR );

	if ( irq )
	{
		WriteWord( base, RTL_ISR, irq );

		if ( irq & RTL_RX_OVERFLOW )
		{
			base->Stats.Overruns++;
		}
	}

	if ( base->Registers[RTL_COMMAND] & RTL_RX_EMPTY )
	{
		return ( ETH_RX_EMPTY );
	}

	PCIEth_Barrier();

	index = base->RxIndex;
	header = LE_SWAP32( *(volatile U32 *) ( base->DMA + index ) );
	length = header >> 16;

	// An incomplete header remains owned by the chip.
	if ( length == RTL_RX_INCOMPLETE_LENGTH )
	{
		return ( ETH_RX_EMPTY );
	}

	if ( ( length < RTL_CRC_BYTES ) || ( length > RTL_RX_BYTES - RTL_RX_HEADER_BYTES ) )
	{
		return ( ETH_RX_FAULT );
	}

	result = ETH_RX_BAD;

	if ( ( header & RTL_RX_OK ) && ( ! ( header & RTL_RX_ERRORS ) ) &&
		( length >= ETH_HEADER_BYTES + RTL_CRC_BYTES ) && ( length <= ETH_FRAME_BYTES + RTL_CRC_BYTES ) )
	{
		index = ( index + RTL_RX_HEADER_BYTES ) % RTL_RX_BYTES;
		result = length - RTL_CRC_BYTES;
		first = RTL_RX_BYTES - index;

		if ( first > (U32) result )
		{
			first = result;
		}

		IExec->CopyMem( base->DMA + index, base->ReceiveFrame, first );

		if ( first < (U32) result )
		{
			IExec->CopyMem( base->DMA, base->ReceiveFrame + first, result - first );
		}
	}

	base->RxIndex = ( base->RxIndex + RTL_RX_HEADER_BYTES + length + 3 ) & ( RTL_RX_BYTES - 1 ) & ~3U;

	PCIEth_Barrier();

	WriteWord( base, RTL_CAPR, base->RxIndex - RTL_CAPR_OFFSET );

	return ( result );
}

// --
