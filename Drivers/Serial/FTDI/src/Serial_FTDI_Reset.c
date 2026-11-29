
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
Serial_FTDI_Reset( struct SerialContext *ctx, struct SerialUnit *unit )
{
	U8 type;

	type = REQTYPE_Write | REQTYPE_Vendor | REQTYPE_Device;

	return ( ( Serial_Control( ctx, unit, type, 0, 0, 0, NULL, 0 ) ) &&
		( Serial_Control( ctx, unit, type, 2, 0, 0, NULL, 0 ) ) &&
		( Serial_Control( ctx, unit, type, 1, 0x0303, 0, NULL, 0 ) ) );
}

// --
