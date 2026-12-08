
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
Controller_Link( struct PCIEthBase *base )
{
	return ( ! ( base->Registers[RTL_MEDIASTATUS] & RTL_LINK_DOWN ) );
}

// --
