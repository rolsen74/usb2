
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "U2F.h"

#include <proto/dos.h>
#include <string.h>

// --

static U64
MonotonicMicroseconds( void )
{
	struct TimeVal now;

	IU2FTimer->GetUpTime( & now );

	return ( (U64) now.Seconds * 1000000 + now.Microseconds );
}

// --

static BOOL
SendMessage( struct U2FDevice *device, U8 command, const U8 *data, U32 length )
{
	U8 report[U2F_REPORT_SIZE];
	U32 header;
	U32 count;
	U8 sequence;

	sequence = 0;
	header = 7;

	memset( report, 0, sizeof( report ) );

	memcpy( report, device->Channel, sizeof( device->Channel ) );

	report[4] = command;
	report[5] = length >> 8;
	report[6] = length;

	for( ;; )
	{
		count = U2F_REPORT_SIZE - header;

		if ( count > length )
		{
			count = length;
		}

		memcpy( report + header, data, count );

		if ( ! U2F_Report( device, FALSE, report, 1000000 ) )
		{
			return ( FALSE );
		}

		data += count;
		length -= count;

		if ( ! length )
		{
			return ( TRUE );
		}

		header = 5;

		memset( report + 4, 0, sizeof( report ) - 4 );

		report[4] = sequence++;
	}
}

// --

static BOOL
ReadReport( struct U2FDevice *device, U8 *report, U64 deadline )
{
	U64 now;

	do
	{
		now = MonotonicMicroseconds();

		if ( ( now >= deadline ) ||
			( ! U2F_Report( device, TRUE, report, deadline - now ) ) )
		{
			return ( FALSE );
		}
	}
	while( memcmp( report, device->Channel, sizeof( device->Channel ) ) );

	return ( TRUE );
}

// --

static BOOL
ReadMessage( struct U2FDevice *device, U8 command, U8 *data, U32 *reply )
{
	U8 report[U2F_REPORT_SIZE];
	U64 deadline;
	U32 length;
	U32 count;
	U32 used;
	U8 sequence;

	deadline = MonotonicMicroseconds();

	deadline += ( command == U2F_MSG ) ? 30000000 : 5000000;

	do
	{
		if ( ! ReadReport( device, report, deadline ) )
		{
			return ( FALSE );
		}

		length = ( (U32) report[5] << 8 ) | report[6];

		if ( ( report[4] == U2F_ERROR ) && ( length == 1 ) )
		{
			FPrintf( ErrorOutput(), "FIDO HID error 0x%02lx.\n", (U32) report[7] );

			return ( FALSE );
		}

		if ( ( report[4] == U2F_KEEPALIVE ) && ( length == 1 ) && ( command == U2F_MSG ) )
		{
			continue;
		}

		if ( ( report[4] != command ) || ( length > U2F_PAYLOAD_MAX ) )
		{
			return ( FALSE );
		}

		// All unallocated clients receive packets on the broadcast channel.
		if ( command == U2F_INIT )
		{
			if ( length < 17 )
			{
				return ( FALSE );
			}

			if ( memcmp( data, report + 7, 8 ) )
			{
				continue;
			}
		}

		break;
	}
	while( TRUE );

	used = ( length < 57 ) ? length : 57;
	sequence = 0;

	memcpy( data, report + 7, used );

	while( used < length )
	{
		if ( ( ! ReadReport( device, report, deadline ) ) || ( report[4] != sequence ) )
		{
			return ( FALSE );
		}

		count = length - used;

		if ( count > 59 )
		{
			count = 59;
		}

		memcpy( data + used, report + 5, count );

		used += count;
		sequence++;
	}

	*reply = length;

	return ( TRUE );
}

// --

BOOL
U2F_Exchange( struct U2FDevice *device, U8 command, U8 *data, U32 length, U32 *reply )
{
	if ( ( length > U2F_PAYLOAD_MAX ) || ( ! SendMessage( device, command, data, length ) ) )
	{
		return ( FALSE );
	}

	return ( ReadMessage( device, command, data, reply ) );
}

// --

BOOL
U2F_Initialize( struct U2FDevice *device, U8 *data )
{
	struct TimeVal now;

	static const U8 broadcast[] = { 0xff, 0xff, 0xff, 0xff };
	static const U8 reserved[] = { 0, 0, 0, 0 };
	U32 nonce[2];
	U32 reply;

	IU2FTimer->GetSysTime( & now );

	// Correlates the broadcast reply with this request.
	nonce[0] = now.Seconds;
	nonce[1] = now.Microseconds;

	memcpy( data, nonce, sizeof( nonce ) );

	memcpy( device->Channel, broadcast, sizeof( broadcast ) );

	if ( ( ! U2F_Exchange( device, U2F_INIT, data, sizeof( nonce ), & reply ) ) ||
		( ! memcmp( data + 8, broadcast, sizeof( broadcast ) ) ) ||
		( ! memcmp( data + 8, reserved, sizeof( reserved ) ) ) )
	{
		return ( FALSE );
	}

	memcpy( device->Channel, data + 8, sizeof( device->Channel ) );

	return ( TRUE );
}

// --
