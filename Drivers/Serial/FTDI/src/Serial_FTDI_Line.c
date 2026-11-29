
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
Serial_FTDI_Format( struct SerialContext *ctx, struct SerialUnit *unit, const U8 *line, S32 send_break )
{
	U16 value;

	value = line[6] | ( (U16) line[5] << 8 ) | ( (U16) line[4] << 11 );

	if ( send_break )
	{
		value |= 0x4000;
	}

	return ( Serial_Control( ctx, unit, REQTYPE_Write | REQTYPE_Vendor | REQTYPE_Device,
		4, value, 0, NULL, 0 ) );
}

// --

SEC_CODE S32
Serial_FTDI_Line( struct SerialContext *ctx, struct SerialUnit *unit, const U8 *line )
{
	static const U8 fraction[] = { 0, 3, 2, 4, 1, 5, 6, 7 };

	U32 baud;
	U32 eighths;
	U32 divisor;
	U32 actual;
	U32 error;

	baud = line[0] | ( (U32) line[1] << 8 ) | ( (U32) line[2] << 16 ) | ( (U32) line[3] << 24 );

	if ( ( baud < 183 ) || ( baud > 3000000 ) )
	{
		return ( SerErr_BaudMismatch );
	}

	eighths = ( 24000000 + baud / 2 ) / baud;

	if ( eighths < 16 )
	{
		eighths = ( baud > 2500000 ) ? 8 : 12;
	}

	if ( eighths > 0x1ffff )
	{
		eighths = 0x1ffff;
	}

	actual = 24000000 / eighths;
	error = ( actual > baud ) ? actual - baud : baud - actual;

	if ( error * 100 > baud * 3 )
	{
		return ( SerErr_BaudMismatch );
	}

	divisor = ( eighths >> 3 ) | ( (U32) fraction[eighths & 7] << 14 );

	if ( eighths <= 12 )
	{
		divisor = ( eighths == 12 ) ? 1 : 0;
	}

	if ( ! Serial_FTDI_Format( ctx, unit, line, FALSE ) )
	{
		return ( SerErr_DevBusy );
	}

	if ( ! Serial_Control( ctx, unit, REQTYPE_Write | REQTYPE_Vendor | REQTYPE_Device,
		3, divisor, divisor >> 16, NULL, 0 ) )
	{
		if ( unit->Line[6] )
		{
			Serial_FTDI_Format( ctx, unit, unit->Line, FALSE );
		}

		return ( SerErr_DevBusy );
	}

	return ( 0 );
}

// --
