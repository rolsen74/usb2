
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
Controller_Link( struct PCIEthBase *base )
{
	return ( ( Read( base, INTEL_STATUS ) & INTEL_STATUS_LINK ) != 0 );
}

// --
