
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIEthernet.h"

// --

SEC_CODE BOOL
PCIEth_ValidAddress( const U8 *address )
{
	U32 index;
	U8 bits;

	bits = 0;

	for( index = 0; index < ETH_ADDR_BYTES; index++ )
	{
		bits |= address[index];
	}

	return ( ( bits ) && ( ! ( address[0] & 1 ) ) );
}

// --
