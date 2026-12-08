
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
RTL8139_Reset( struct PCIEthBase *base, struct DOSIFace *dos )
{
	U32 attempt;

	base->Registers[RTL_COMMAND] = RTL_RESET;

	// QEMU clears reset synchronously. At probe, allow slower hardware extra time.
	for( attempt = 0; attempt < 1000; attempt++ )
	{
		if ( ! ( base->Registers[RTL_COMMAND] & RTL_RESET ) )
		{
			return ( TRUE );
		}

		if ( ( dos ) && ( attempt < 5 ) )
		{
			dos->Delay( 1 );
		}
	}

	return ( FALSE );
}

// --
