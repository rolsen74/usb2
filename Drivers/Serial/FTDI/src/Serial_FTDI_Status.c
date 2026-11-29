
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Serial_FTDI_Status( struct SerialContext *ctx, struct SerialUnit *unit, const U8 *data )
{
	U8 previous;
	U8 modem;
	U8 line;
	U8 state;

	previous = unit->UartState;
	modem = data[0];
	line = data[1];
	state = ( ( modem & 0x10 ) ? SERIAL_UART_CTS : 0 ) |
		( ( modem & 0x20 ) ? SERIAL_UART_DSR : 0 ) |
		( ( modem & 0x40 ) ? SERIAL_UART_RING : 0 ) |
		( ( modem & 0x80 ) ? SERIAL_UART_DCD : 0 ) |
		( ( line & 0x02 ) ? SERIAL_UART_OVERRUN : 0 ) |
		( ( line & 0x04 ) ? SERIAL_UART_PARITY : 0 ) |
		( ( line & 0x08 ) ? SERIAL_UART_FRAME : 0 ) |
		( ( line & 0x10 ) ? SERIAL_UART_BREAK : 0 );
	unit->UartState = state;

	if ( state & ( SERIAL_UART_OVERRUN | SERIAL_UART_PARITY | SERIAL_UART_FRAME ) )
	{
		unit->Overrun = TRUE;
	}

	if ( ( state & SERIAL_UART_BREAK ) && ( ! ( previous & SERIAL_UART_BREAK ) ) )
	{
		Serial_Read_Break( ctx, unit );
	}
}

// --
