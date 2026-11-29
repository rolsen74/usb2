
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Serial_Startup( struct SerialContext *ctx, struct SerialUnit *unit )
{
	return ( Serial_FTDI_Reset( ctx, unit ) && Serial_DefaultLine( ctx, unit ) );
}

// --
