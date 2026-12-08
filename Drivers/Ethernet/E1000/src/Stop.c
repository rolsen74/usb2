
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
Controller_Stop( struct PCIEthBase *base )
{
	Write( base, INTEL_IMC, 0xffffffffU );

	Write( base, INTEL_RCTL, 0 );

	Write( base, INTEL_TCTL, 0 );

	(void) Read( base, INTEL_STATUS );
}

// --
