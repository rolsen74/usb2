
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"

// --

LONG
SmartCard_Receive( struct SmartCardReader *reader, U8 slot, U8 sequence, U8 expected,
	U32 capacity, U32 start, U32 budget, enum SmartCardReceiveMode mode, U32 *length, S32 *usbError )
{
	U8 *buffer;
	U8 status;
	U32 actual;
	U32 window;
	U32 now;
	U32 timeout;
	U32 wait;
	BOOL recovering;

	recovering = ( mode == CCID_RECEIVE_RECOVERY ) || ( mode == CCID_RECEIVE_ABORT );
	buffer = reader->Buffer;
	wait = reader->WaitUS[slot];
	timeout = mode == CCID_RECEIVE_SECURE ? budget : MAX( CCID_IO_US, wait );

	if ( ( ! wait ) && ( ! recovering ) && ( mode != CCID_RECEIVE_SECURE ) && ( expected == 0x80 ) )
	{
		timeout = MIN( budget, CCID_UNKNOWN_WAIT_US );
	}
	if ( ( ! recovering ) && ( reader->FirstWaitUS ) )
	{
		timeout = MAX( timeout, reader->FirstWaitUS );
	}

	window = SmartCard_Now( reader );

	for( ;; )
	{
		now = SmartCard_Now( reader );

		if ( now - window >= timeout )
		{
			*usbError = USB2Err_Host_Timeout;

			return ( USB2SC_USBError );
		}

		*usbError = SmartCard_Transfer( reader, reader->In, CMD_READ, buffer, capacity,
			start, budget, timeout - ( now - window ), &actual );

		if ( *usbError )
		{
			return ( ( *usbError == USB2Err_Device_Detached ) ? USB2SC_NoReader : USB2SC_USBError );
		}

		if ( ( actual < CCID_HEADER ) || ( actual > reader->Info.MaxMessage ) )
		{
			// An aborted reply can end with an incomplete frame.
			if ( recovering )
			{
				continue;
			}

			return ( USB2SC_ProtocolError );
		}

		if ( ( buffer[5] != slot ) || ( buffer[6] != sequence ) )
		{
			continue;
		}

		*length = CCID_Read32( buffer + 1 );
		status = buffer[7] >> 6;

		if ( ( mode == CCID_RECEIVE_ABORT ) && ( ( *length ) || ( actual != CCID_HEADER ) ) )
		{
			// Only a complete, empty SlotStatus frame can acknowledge ABORT.
			continue;
		}

		if ( ( buffer[0] != expected ) || ( ( buffer[7] & 0x3f ) > 2 ) || ( status == 3 ) )
		{
			if ( recovering )
			{
				continue;
			}

			return ( USB2SC_ProtocolError );
		}

		if ( *length > reader->Info.MaxMessage - CCID_HEADER )
		{
			if ( recovering )
			{
				continue;
			}

			return ( USB2SC_ProtocolError );
		}

		if ( *length != actual - CCID_HEADER )
		{
			if ( recovering )
			{
				continue;
			}

			if ( ( actual < capacity ) && ( *length > actual - CCID_HEADER ) )
			{
				// A short packet ended an interrupted reply (CCID 6.2.7).
				*length = 0;
				buffer[8] = 0xff;

				return ( USB2SC_ReaderError );
			}

			return ( USB2SC_ProtocolError );
		}

		if ( status == 2 )
		{
			// APDU readers manage card timing internally. Use a bounded
			// estimate when the negotiated wait time is unavailable.
			if ( ( wait ) && ( mode != CCID_RECEIVE_SECURE ) )
			{
				timeout = MAX( CCID_IO_US, MIN( (uint64_t) MAX( 1U, buffer[8] ) * wait, budget ) );
			}
			else
			{
				// Protocol timing is unknown. Use the remaining command budget.
				timeout = budget;
			}

			window = SmartCard_Now( reader );

			continue;
		}

		reader->WirePending = FALSE;

		return ( ( status == 1 ) ? USB2SC_ReaderError : USB2SC_Okay );
	}
}

// --
