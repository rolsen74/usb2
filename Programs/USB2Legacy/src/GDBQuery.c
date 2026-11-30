
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define GDB_PACKET_MAX 4096

// --

static S32
HexDigit( U8 digit )
{
	if ( ( digit >= '0' ) && ( digit <= '9' ) )
	{
		return ( digit - '0' );
	}

	if ( ( digit >= 'a' ) && ( digit <= 'f' ) )
	{
		return ( digit - 'a' + 10 );
	}

	if ( ( digit >= 'A' ) && ( digit <= 'F' ) )
	{
		return ( digit - 'A' + 10 );
	}

	return ( -1 );
}

// --

static S32
ReadReply( struct USB2_EPResource *in, struct USB2_EPResource *out )
{
	U8 chunk[1024];
	U8 packet[GDB_PACKET_MAX];
	U8 checksum;
	U8 byte;
	U8 ack;
	U32 length;
	U32 idx;
	U32 transfers;
	S32 actual;
	S32 high;
	S32 low;
	S32 started;

	length = 0;
	started = FALSE;

	for ( transfers = 0; transfers < 16; transfers++ )
	{
		actual = Legacy_BulkTransfer( in, chunk, sizeof( chunk ), TRUE );

		if ( actual <= 0 )
		{
			return ( FALSE );
		}

		for ( idx = 0; idx < (U32) actual; idx++ )
		{
			byte = chunk[idx];

			if ( ! started )
			{
				if ( byte == '-' )
				{
					return ( -1 );
				}

				started = byte == '$';

				continue;
			}

			if ( length == sizeof( packet ) )
			{
				return ( FALSE );
			}

			packet[length++] = byte;

			if ( ( length >= 3 ) && ( packet[length - 3] == '#' ) )
			{
				length -= 3;

				goto complete;
			}
		}
	}

	return ( FALSE );

complete:

	high = HexDigit( packet[length + 1] );

	low = HexDigit( packet[length + 2] );

	checksum = 0;

	for ( idx = 0; idx < length; idx++ )
	{
		checksum += packet[idx];
	}

	ack = ( ( high >= 0 ) && ( low >= 0 ) && ( checksum == high * 16 + low ) ) ? '+' : '-';

	if ( ( Legacy_BulkTransfer( out, &ack, 1, FALSE ) != 1 ) || ( ack == '-' ) )
	{
		return ( FALSE );
	}

	if ( ! length )
	{
		puts( "The remote stub returned an empty capability reply." );

		return ( TRUE );
	}

	for ( idx = 0; idx < length; idx++ )
	{
		byte = packet[idx];

		putchar( ( byte >= 0x20 && byte < 0x7f ) ? byte : '.' );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

static S32
Query( struct USB2_EPResource *in, struct USB2_EPResource *out )
{
	static const char digits[] = "0123456789abcdef";

	U8 request[] = "$qSupported#00";
	U8 checksum;
	U32 idx;
	U32 tries;
	S32 result;

	checksum = 0;

	for ( idx = 1; request[idx] != '#'; idx++ )
	{
		checksum += request[idx];
	}

	request[idx + 1] = digits[checksum >> 4];
	request[idx + 2] = digits[checksum & 15];

	for ( tries = 0; tries < 3; tries++ )
	{
		if ( Legacy_BulkTransfer( out, request, sizeof( request ) - 1, FALSE ) != sizeof( request ) - 1 )
		{
			return ( FALSE );
		}

		result = ReadReply( in, out );

		if ( result >= 0 )
		{
			return ( result );
		}
	}

	return ( FALSE );
}

// --

S32
Legacy_GDB( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	U32 number;
	S32 result;

	number = target->Interface.IFC_Num;

	out = Legacy_BulkEndpoint( reg, number, target->Outputs[0] );

	if ( ! out )
	{
		return ( FALSE );
	}

	result = FALSE;

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( in )
	{
		result = Query( in, out );

		USB2_EPRes_Release( in );
	}

	USB2_EPRes_Release( out );

	return ( result );
}

// --
