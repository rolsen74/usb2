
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
Serial_DefaultLine( struct SerialContext *ctx, struct SerialUnit *unit )
{
	U8 line[7];

	line[0] = 0x80;
	line[1] = 0x25;
	line[2] = 0;
	line[3] = 0;
	line[4] = 0;
	line[5] = 0;
	line[6] = 8;

	if ( SERIAL_IS_FTDI )
	{
		if ( Serial_FTDI_Line( ctx, unit, line ) )
		{
			return ( FALSE );
		}
	}
	else if ( ( ( ! unit->ACM ) || ( unit->ACMCapabilities & SERIAL_ACM_LINE ) ) &&
		( ! Serial_Control( ctx, unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
			0x20, 0, unit->ACM ? unit->StartMsg->InterfaceDescriptor->InterfaceNumber : 0, line, sizeof( line ) ) ) )
	{
		return ( FALSE );
	}

	CopyMem( line, unit->Line, sizeof( line ) );

	return ( TRUE );
}

// --
