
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
Controller_Stop( struct PCIEthBase *base )
{
	WriteWord( base, RTL_IMR, 0 );

	base->Registers[RTL_COMMAND] = 0;

	(void) base->Registers[RTL_COMMAND];
}

// --
