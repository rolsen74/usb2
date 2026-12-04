
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "../../../inc_Private/usb2_smartcard_atr.h"
#include <interfaces/usb2smartcard.h>
#include <proto/dos.h>
#include <time.h>

// --

#define ICCD_POLL_WINDOW_MS 5000U
#define ICCD_B_EXTENDED_WINDOW_MS 30000U
#define ICCD_B_CONTROL_MAX 4096U
#define ICCD_B_COMPLETE 0x00
#define ICCD_B_FIRST 0x01
#define ICCD_B_LAST 0x02
#define ICCD_B_MORE 0x03
#define ICCD_B_CONTINUE 0x10
#define ICCD_DOS_TICK_MS 20U
#define ICCD_POLL_LIMIT ( ICCD_POLL_WINDOW_MS / ICCD_DOS_TICK_MS + 1U )
#define ICCD_B_EXTENDED_POLLS ( ICCD_B_EXTENDED_WINDOW_MS / ICCD_DOS_TICK_MS + 1U )

// --

static void
PrintATR( const U8 *atr, U32 size )
{
	U32 idx;

	fputs( "ICC ATR", stdout );

	for ( idx = 0; idx < size; idx++ )
	{
		printf( " %02X", (unsigned) atr[idx] );
	}

	putchar( '\n' );
}

// --

static S32
MonotonicMs( U64 *milliseconds )
{
	struct timespec now;

	if ( clock_gettime( CLOCK_MONOTONIC, &now ) )
	{
		return ( FALSE );
	}

	*milliseconds = (U64) now.tv_sec * 1000 + now.tv_nsec / 1000000;

	return ( TRUE );
}

// --

static S32
PollStatusA( struct USB2_Register *reg, U16 interface, U64 deadline )
{
	U64 start;
	U64 end;
	U64 now;
	U32 attempt;
	U32 timeout;
	U8 status;

	if ( ! MonotonicMs( &start ) )
	{
		return ( -1 );
	}

	end = start + ICCD_POLL_WINDOW_MS;

	if ( ( deadline ) && ( deadline < end ) )
	{
		end = deadline;
	}

	for ( attempt = 0; attempt < ICCD_POLL_LIMIT; attempt++ )
	{
		if ( ( ! MonotonicMs( &now ) ) || ( now >= end ) )
		{
			break;
		}

		timeout = ( end - now ) * 1000U;

		if ( ( Legacy_ControlTimeout( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0xa0, 0, interface, &status, 1, MIN( timeout, LEGACY_TIMEOUT ) ) != 1 ) ||
			( ! MonotonicMs( &now ) ) || ( now >= end ) )
		{
			break;
		}

		if ( ( status & 0xf0 ) != 0x40 )
		{
			return ( status );
		}

		if ( end - now < ICCD_DOS_TICK_MS )
		{
			break;
		}

		Delay( 1 );
	}

	return ( -1 );
}

// --

static S32
PowerOffA( struct USB2_Register *reg, U16 interface )
{
	return ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x63, 0, interface, NULL, 0 ) == 0 );
}

// --

static S32
ReadATRA( struct USB2_Register *reg, U16 interface, U8 *atr )
{
	S32 actual;

	actual = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x62, 0, interface, atr, USB2SMARTCARD_ATR_MAX );

	if ( ( actual < 0 ) || ( actual > USB2SMARTCARD_ATR_MAX ) || ( ! USB2_SmartCardValidATR( atr, actual ) ) )
	{
		fputs( "ICCD Version A activation did not return a valid ATR.\n", stderr );

		return ( 0 );
	}

	return ( actual );
}

// --

S32
Legacy_ICCDAtr( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	U8 atr[USB2SMARTCARD_ATR_MAX];
	S32 actual;
	S32 cleanup;
	U16 interface;

	interface = target->Interface.IFC_Num;

	if ( ! PowerOffA( reg, interface ) )
	{
		fputs( "ICCD Version A initial power-off could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	if ( PollStatusA( reg, interface, 0 ) != 0x10 )
	{
		fputs( "ICCD Version A did not become ready to send the ATR.\n", stderr );

		if ( ! PowerOffA( reg, interface ) )
		{
			fputs( "ICCD Version A recovery power-off could not be confirmed.\n", stderr );
		}

		return ( FALSE );
	}

	actual = ReadATRA( reg, interface, atr );

	cleanup = PowerOffA( reg, interface );

	if ( actual )
	{
		PrintATR( atr, actual );
	}

	if ( ! cleanup )
	{
		fputs( "ICCD Version A final power-off could not be confirmed.\n", stderr );
	}

	return ( ( actual ) && ( cleanup ) );
}

// --

S32
Legacy_ICCDStatus( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	const char *state;
	U8 status;

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0xa0, 0, target->Interface.IFC_Num, &status, 1 ) != 1 )
	{
		return ( FALSE );
	}

	state = NULL;

	if ( status == 0x00 )
	{
		state = "ready for command";
	}
	else if ( status == 0x20 )
	{
		state = "ready to send status words only";
	}
	else if ( status == 0x80 )
	{
		state = "mute";
	}
	else if ( ( status >= 0x10 ) && ( status <= 0x13 ) )
	{
		state = "context-dependent transfer status";
	}

	printf( "ICC status 0x%02X", (unsigned) status );

	if ( ( status & 0xf0 ) == 0x40 )
	{
		printf( " (busy, counter %u)", (unsigned) ( status & 0x0f ) );
	}
	else if ( state )
	{
		printf( " (%s)", state );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

static S32
ValidStatusB( const U8 *reply )
{
	U8 state;
	U8 outcome;

	state = reply[0] & 3;
	outcome = reply[0] >> 6;

	return ( ( state < 3 ) && ( outcome <= 1 ) && ( ! ( reply[0] & 0x3c ) ) &&
		( ! reply[2] ) && ( ( outcome ) || ( ! reply[1] ) ) );
}

// --

static S32
PowerOffB( struct USB2_Register *reg, U16 interface, S32 report )
{
	static const char * const states[] = { "active", "inactive", "virtually absent" };

	U8 reply[3];
	U8 state;
	S32 sent;
	S32 confirmed;

	sent = Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x63, 0, interface, NULL, 0 ) == 0;

	if ( ! sent )
	{
		fputs( "ICCD Version B power-off transfer failed.\n", stderr );

	}

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x81, 0, interface, reply, sizeof( reply ) ) != sizeof( reply ) )
	{
		fputs( "ICCD Version B slot status could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	if ( ! ValidStatusB( reply ) )
	{
		fputs( "ICCD Version B slot status reply is malformed.\n", stderr );

		return ( FALSE );
	}

	state = reply[0] & 3;
	confirmed = ( sent ) && ( reply[0] == 2 );

	if ( ( report ) || ( ! confirmed ) )
	{
		fprintf( report ? stdout : stderr,
			"ICC %s, power-off %s (status 0x%02X, error 0x%02X)\n", states[state],
			confirmed ? "completed" : "unconfirmed", (unsigned) reply[0], (unsigned) reply[1] );
	}

	return ( confirmed );
}

// --

S32
Legacy_ICCDPowerOffStatus( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	return ( PowerOffB( reg, target->Interface.IFC_Num, TRUE ) );
}

// --

static S32
ReadBlockB( struct USB2_Register *reg, U16 interface, U8 *reply, U16 capacity, const char *phase, U64 deadline, U32 poll_limit )
{
	U64 now;
	U32 attempt;
	U32 delay;
	U32 ticks;
	U32 timeout;
	S32 actual;

	for ( attempt = 0; attempt < poll_limit; attempt++ )
	{
		if ( ( ! MonotonicMs( &now ) ) || ( now >= deadline ) )
		{
			break;
		}

		timeout = ( deadline - now ) * 1000U;

		actual = Legacy_ControlTimeout( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0x6f, 0, interface, reply, capacity, MIN( timeout, LEGACY_TIMEOUT ) );

		if ( ( actual < 1 ) || ( actual > capacity ) ||
			( ! MonotonicMs( &now ) ) || ( now >= deadline ) )
		{
			break;
		}

		if ( ( reply[0] <= ICCD_B_MORE ) || ( reply[0] == ICCD_B_CONTINUE ) )
		{
			return ( actual );
		}

		if ( ( reply[0] == 0x40 ) && ( actual == 4 ) && ( ValidStatusB( reply + 1 ) ) )
		{
			fprintf( stderr, "ICCD Version B %s status 0x%02X, error 0x%02X.\n",
				phase, (unsigned) reply[1], (unsigned) reply[2] );

			break;
		}

		if ( ( reply[0] != 0x80 ) || ( actual != 3 ) )
		{
			break;
		}

		delay = ( ( (U32) reply[2] << 8 ) | reply[1] ) * 10;

		// DOS Delay uses 50 Hz ticks. Round up the card's 10 ms units.
		ticks = delay ? ( delay + ICCD_DOS_TICK_MS - 1 ) / ICCD_DOS_TICK_MS : 1;

		if ( ( attempt + 1 == poll_limit ) ||
			( ticks * ICCD_DOS_TICK_MS >= deadline - now ) )
		{
			break;
		}

		Delay( ticks );
	}

	return ( 0 );
}

// --

static S32
ReadDataB( struct USB2_Register *reg, U16 interface, U8 *reply, U16 capacity, const char *phase )
{
	U64 now;
	S32 actual;

	if ( ! MonotonicMs( &now ) )
	{
		return ( 0 );
	}

	actual = ReadBlockB( reg, interface, reply, capacity, phase, now + ICCD_POLL_WINDOW_MS, ICCD_POLL_LIMIT );

	if ( actual )
	{
		if ( reply[0] == ICCD_B_COMPLETE )
		{
			return ( actual - 1 );
		}

		fprintf( stderr, "ICCD Version B %s returned a chained block.\n", phase );
	}

	return ( 0 );
}

// --

static S32
ActivateB( struct USB2_Register *reg, U16 interface, U8 *reply )
{
	S32 length;

	length = 0;

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x62, 1, interface, NULL, 0 ) == 0 )
	{
		length = ReadDataB( reg, interface, reply, USB2SMARTCARD_ATR_MAX + 1, "activation" );
	}

	if ( ! USB2_SmartCardValidATR( reply + 1, length ) )
	{
		fputs( "ICCD Version B activation did not return a valid ATR.\n", stderr );

		return ( 0 );
	}

	return ( length );
}

// --

static S32
FinishB( struct USB2_Register *reg, U16 interface )
{
	S32 cleanup;

	// An unsuccessful OUT transfer can still leave the card active.
	cleanup = PowerOffB( reg, interface, FALSE );

	if ( ! cleanup )
	{
		fputs( "ICCD Version B final power-off could not be confirmed.\n", stderr );
	}

	return ( cleanup );
}

// --

S32
Legacy_ICCDBAtr( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	U8 reply[USB2SMARTCARD_ATR_MAX + 1];
	U16 interface;
	S32 length;
	S32 cleanup;

	interface = target->Interface.IFC_Num;

	if ( ! PowerOffB( reg, interface, FALSE ) )
	{
		return ( FALSE );
	}

	length = ActivateB( reg, interface, reply );

	cleanup = FinishB( reg, interface );

	if ( length )
	{
		PrintATR( reply + 1, length );
	}

	return ( ( length ) && ( cleanup ) );
}

// --

static S32
HexDigit( char value )
{
	if ( ( value >= '0' ) && ( value <= '9' ) )
	{
		return ( value - '0' );
	}

	if ( ( value >= 'A' ) && ( value <= 'F' ) )
	{
		return ( value - 'A' + 10 );
	}

	if ( ( value >= 'a' ) && ( value <= 'f' ) )
	{
		return ( value - 'a' + 10 );
	}

	return ( -1 );
}

// --

static U16
ParseShortAPDU( const char *text, U8 *command, U16 *expected )
{
	U16 length;
	U16 with_data;
	S32 high;
	S32 low;

	length = 0;

	while( *text )
	{
		if ( ( *text == ' ' ) || ( *text == '\t' ) )
		{
			text++;

			continue;
		}

		high = HexDigit( text[0] );

		low = HexDigit( text[1] );

		if ( ( length == USB2SMARTCARD_APDU_MAX ) || ( high < 0 ) || ( low < 0 ) )
		{
			return ( 0 );
		}

		command[length++] = ( high << 4 ) | low;
		text += 2;
	}

	if ( length < 4 )
	{
		return ( 0 );
	}

	*expected = 0;

	if ( length == 4 )
	{
		return ( length );
	}

	if ( length > 5 )
	{
		with_data = 5 + command[4];

		if ( ( ! command[4] ) || ( ( length != with_data ) && ( length != with_data + 1 ) ) )
		{
			return ( 0 );
		}

		if ( length == with_data )
		{
			return ( length );
		}
	}

	*expected = command[length - 1] ? command[length - 1] : 256;

	return ( length );
}

// --

static void
PrintAPDUResponse( const U8 *reply, S32 length )
{
	S32 idx;

	if ( length > 2 )
	{
		fputs( "ICC response data", stdout );

		for ( idx = 0; idx < length - 2; idx++ )
		{
			printf( " %02X", (unsigned) reply[idx] );
		}

		putchar( '\n' );
	}

	printf( "ICC status SW1=%02X SW2=%02X\n", (unsigned) reply[length - 2], (unsigned) reply[length - 1] );
}

// --

static U32
ControllerLimitA( const struct LegacyTarget *target )
{
	U32 hcd;

	if ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_HCDController, &hcd, sizeof( hcd ) ) != sizeof( hcd ) )
	{
		return ( 0 );
	}

	switch ( hcd )
	{
		case HCDTYPE_OHCI: return ( 2 * 4096 );
		case HCDTYPE_EHCI: return ( 5 * 4096 );
		case HCDTYPE_UHCI:
		case HCDTYPE_XHCI: return ( 65535 );
		default: return ( 0 );
	}
}

// --

static S32
ExchangeAPDUA( struct USB2_Register *reg, U16 interface, U8 *command, U32 size, U8 *reply,
	U32 capacity, U32 limit, U32 out_limit )
{
	U8 *block;
	U64 now;
	U64 deadline;
	U32 timeout;
	U32 offset;
	U32 count;
	U32 length;
	U16 level;
	U16 requested;
	S32 status;
	S32 actual;
	S32 final;

	block = malloc( capacity == 2 ? 2 : limit );

	if ( ! block )
	{
		return ( 0 );
	}

	length = 0;
	offset = 0;
	status = PollStatusA( reg, interface, 0 );

	if ( ( status ) || ( ! MonotonicMs( &now ) ) )
	{
		goto bailout;
	}

	deadline = now + ICCD_B_EXTENDED_WINDOW_MS;

	while ( offset < size )
	{
		count = MIN( out_limit, size - offset );
		final = count == size - offset;
		level = offset ? ( final ? ICCD_B_LAST : ICCD_B_MORE ) : ( final ? ICCD_B_COMPLETE : ICCD_B_FIRST );

		if ( ( ! MonotonicMs( &now ) ) || ( now >= deadline ) )
		{
			goto bailout;
		}

		timeout = MIN( LEGACY_TIMEOUT, ( deadline - now ) * 1000U );

		if ( Legacy_ControlTimeout( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
			0x65, level << 8, interface, command + offset, count, timeout ) != (S32) count )
		{
			goto bailout;
		}

		offset += count;

		if ( ! final )
		{
			status = PollStatusA( reg, interface, deadline );

			if ( status != ( level == ICCD_B_FIRST ? 0x11 : 0x13 ) )
			{
				goto bailout;
			}
		}
	}

	for ( ;; )
	{
		status = PollStatusA( reg, interface, deadline );

		if ( ( ! MonotonicMs( &now ) ) || ( now >= deadline ) )
		{
			break;
		}

		if ( ! length )
		{
			if ( ( status != 0x10 ) && ( status != 0x11 ) && ( status != 0x20 ) )
			{
				break;
			}

			final = status != 0x11;
		}
		else
		{
			if ( ( status != 0x12 ) && ( status != 0x13 ) )
			{
				break;
			}

			final = status == 0x12;
		}

		if ( ( capacity == 2 ) && ( status != 0x20 ) )
		{
			break;
		}

		requested = status == 0x20 ? 2 : limit;
		timeout = MIN( LEGACY_TIMEOUT, ( deadline - now ) * 1000U );

		actual = Legacy_ControlTimeout( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0x6f, 0, interface, block, requested, timeout );

		if ( ( actual <= 0 ) || ( actual > requested ) || ( (U32) actual > capacity - length ) ||
			( ( status == 0x20 ) && ( actual != 2 ) ) )
		{
			break;
		}

		memcpy( reply + length, block, actual );

		length += actual;

		if ( ( final ) && ( length >= 2 ) )
		{
			free( block );

			return ( length );
		}

		if ( ( final ) || ( length == capacity ) )
		{
			break;
		}
	}

bailout:
	free( block );

	fputs( "ICCD Version A did not return a complete APDU response.\n", stderr );

	return ( 0 );
}

// --

static S32
ExchangeCharacterA( struct USB2_Register *reg, U16 interface, U8 *command, U16 size, U8 *reply, U16 expected )
{
	U16 body;
	S32 status;
	S32 actual;
	S32 received;

	body = size > 5 ? size - 5 : 0;
	received = 0;

	if ( PollStatusA( reg, interface, 0 ) != 0 )
	{
		return ( 0 );
	}

	if ( size == 4 )
	{
		command[4] = 0;
	}

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x65, 0, interface, command, 5 ) != 5 )
	{
		return ( 0 );
	}

	status = PollStatusA( reg, interface, 0 );

	if ( ( status == 0x10 ) && ( body ) )
	{
		if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
			0x65, 0, interface, command + 5, body ) != body )
		{
			return ( 0 );
		}

		status = PollStatusA( reg, interface, 0 );
	}
	else if ( ( status == 0x10 ) && ( expected ) )
	{
		actual = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0x6f, 0, interface, reply, expected );

		if ( ( actual <= 0 ) || ( actual > expected ) )
		{
			return ( 0 );
		}

		received = actual;
		status = PollStatusA( reg, interface, 0 );
	}

	if ( ( status != 0x20 ) || ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x6f, 0, interface, reply + received, 2 ) != 2 ) )
	{
		return ( 0 );
	}

	return ( received + 2 );
}

// --

static S32
ExchangeShortT0A( struct USB2_Register *reg, U16 interface, U8 *command, U16 size, U8 *reply, U16 expected )
{
	U8 follow[5];
	U16 received;
	U16 count;
	S32 length;

	if ( ( size <= 5 ) || ( ! expected ) )
	{
		return ( ExchangeCharacterA( reg, interface, command, size, reply, expected ) );
	}

	length = ExchangeCharacterA( reg, interface, command, size - 1, reply, 0 );
	received = 0;
	follow[0] = command[0];
	follow[1] = 0xc0;
	follow[2] = 0;
	follow[3] = 0;

	while ( ( length >= 2 ) && ( received < expected ) && ( reply[received + length - 2] == 0x61 ) )
	{
		received += length - 2;

		if ( received == expected )
		{
			return ( received + 2 );
		}

		count = reply[received + 1] ? reply[received + 1] : 256;
		count = MIN( count, expected - received );
		follow[4] = count;

		length = ExchangeCharacterA( reg, interface, follow, sizeof( follow ), reply + received, count );

		if ( ( length == 2 ) && ( reply[received] == 0x6c ) )
		{
			count = reply[received + 1] ? reply[received + 1] : 256;

			if ( count > expected - received )
			{
				return ( received + length );
			}

			follow[4] = count;

			length = ExchangeCharacterA( reg, interface, follow, sizeof( follow ), reply + received, count );
		}

		if ( ( length == 2 ) && ( reply[received] == 0x61 ) )
		{
			// A repeated empty continuation cannot make progress.
			return ( 0 );
		}
	}

	return ( length >= 2 ? received + length : 0 );
}

// --

S32
Legacy_ICCDAPDU( struct USB2_Register *reg, const struct LegacyTarget *target, const char *text )
{
	U8 command[USB2SMARTCARD_APDU_MAX];
	U8 atr[USB2SMARTCARD_ATR_MAX];
	U8 *reply;
	U16 interface;
	U16 size;
	U16 expected;
	S32 length;
	S32 cleanup;
	S32 status;

	interface = target->Interface.IFC_Num;
	length = 0;
	cleanup = FALSE;

	size = ParseShortAPDU( text, command, &expected );

	if ( ! size )
	{
		fputs( "ICCD Version A requires a valid short APDU in hexadecimal.\n", stderr );

		return ( FALSE );
	}

	if ( ( target->ICCDAPDU ) &&
		( ( expected ? target->ICCDAPDULimit : size ) > ControllerLimitA( target ) ) )
	{
		fputs( "ICCD Version A response limit exceeds the controller control-transfer capacity.\n", stderr );

		return ( FALSE );
	}

	reply = malloc( expected + 2 );

	if ( ! reply )
	{
		return ( FALSE );
	}

	if ( ! PowerOffA( reg, interface ) )
	{
		fputs( "ICCD Version A initial power-off could not be confirmed.\n", stderr );
	}
	else
	{
		status = PollStatusA( reg, interface, 0 );

		if ( status == 0x10 )
		{
			if ( ReadATRA( reg, interface, atr ) )
			{
				if ( target->ICCDAPDU )
				{
					length = ExchangeAPDUA( reg, interface, command, size, reply, expected + 2, target->ICCDAPDULimit, size );
				}
				else
				{
					length = ExchangeShortT0A( reg, interface, command, size, reply, expected );
				}
			}
		}
		else if ( status >= 0 )
		{
			fprintf( stderr, "ICCD Version A did not become ready to send the ATR (status 0x%02X).\n", (unsigned) status );
		}
		else
		{
			fputs( "Could not read ICCD Version A ATR readiness status.\n", stderr );
		}

		cleanup = PowerOffA( reg, interface );

		if ( ! cleanup )
		{
			fputs( "ICCD Version A final power-off could not be confirmed.\n", stderr );
		}
	}

	if ( length >= 2 )
	{
		PrintAPDUResponse( reply, length );
	}

	free( reply );

	return ( ( length >= 2 ) && ( cleanup ) );
}

// --

static U32
ExchangeExtendedB( struct USB2_Register *reg, U16 interface, U8 *command, U32 size, U8 *reply, U32 capacity, U16 limit );

// --

S32
Legacy_ICCDBAPDU( struct USB2_Register *reg, const struct LegacyTarget *target, const char *text )
{
	U8 command[USB2SMARTCARD_APDU_MAX];
	U8 reply[USB2SMARTCARD_APDU_RESPONSE_MAX];
	U16 interface;
	U16 size;
	U16 expected;
	U16 capacity;
	S32 length;
	S32 cleanup;

	interface = target->Interface.IFC_Num;
	length = 0;

	size = ParseShortAPDU( text, command, &expected );

	if ( ! size )
	{
		fputs( "ICCD Version B requires a valid short APDU in hexadecimal.\n", stderr );

		return ( FALSE );
	}

	if ( ! target->ICCDAPDU )
	{
		fputs( "ICCD Version B interface does not advertise T=1 APDU exchange.\n", stderr );

		return ( FALSE );
	}

	capacity = expected + 2;

	if ( ! PowerOffB( reg, interface, FALSE ) )
	{
		return ( FALSE );
	}

	if ( ActivateB( reg, interface, reply ) )
	{
		length = ExchangeExtendedB( reg, interface, command, size, reply, capacity,
			MIN( target->ICCDAPDULimit, ICCD_B_CONTROL_MAX ) );

		if ( ! length )
		{
			fputs( "ICCD Version B did not return a complete short APDU response.\n", stderr );
		}
	}

	cleanup = FinishB( reg, interface );

	if ( length >= 2 )
	{
		PrintAPDUResponse( reply, length );
	}

	return ( ( length >= 2 ) && ( cleanup ) );
}

// --

static U32
ReadExtendedCommand( const char *path, U8 *command, U32 *size )
{
	FILE *file;

	U32 value;
	S32 failed;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		fprintf( stderr, "Could not open ICCD APDU file %s.\n", path );

		return ( 0 );
	}

	*size = fread( command, 1, USB2SMARTCARD_EXTENDED_COMMAND_MAX + 1, file );

	failed = ferror( file );

	if ( ( fclose( file ) ) || ( failed ) || ( *size < 7 ) ||
		( *size > USB2SMARTCARD_EXTENDED_COMMAND_MAX ) || ( command[4] ) )
	{
		return ( 0 );
	}

	value = ( (U32) command[5] << 8 ) | command[6];

	if ( *size != 7 )
	{
		if ( ! value )
		{
			return ( 0 );
		}

		if ( *size == 7 + value )
		{
			return ( 2 );
		}

		if ( *size != 9 + value )
		{
			return ( 0 );
		}

		value = ( (U32) command[*size - 2] << 8 ) | command[*size - 1];
	}

	return ( ( value ? value : USB2SMARTCARD_EXTENDED_RESPONSE_MAX - 2 ) + 2 );
}

// --

static S32
SendBlockB( struct USB2_Register *reg, U16 interface, U8 level, U8 *data, U16 size, U64 deadline )
{
	U64 now;
	U32 timeout;

	if ( ( ! MonotonicMs( &now ) ) || ( now >= deadline ) )
	{
		return ( FALSE );
	}

	timeout = MIN( LEGACY_TIMEOUT, ( deadline - now ) * 1000U );

	return ( Legacy_ControlTimeout( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x65, (U16) level << 8, interface, data, size, timeout ) == size );
}

// --

static U32
ExchangeExtendedB( struct USB2_Register *reg, U16 interface, U8 *command, U32 size, U8 *reply, U32 capacity, U16 limit )
{
	U8 block[ICCD_B_CONTROL_MAX];
	U64 deadline;
	U64 now;
	U32 offset;
	U32 length;
	U32 count;
	U32 remaining;
	U32 requested;
	U8 level;
	S32 bytes;
	S32 last;

	if ( ! MonotonicMs( &now ) )
	{
		return ( 0 );
	}

	deadline = now + ICCD_B_EXTENDED_WINDOW_MS;
	offset = 0;

	while ( offset < size )
	{
		count = MIN( limit, size - offset );
		last = count == size - offset;

		if ( offset )
		{
			level = last ? ICCD_B_LAST : ICCD_B_MORE;
		}
		else
		{
			level = last ? ICCD_B_COMPLETE : ICCD_B_FIRST;
		}

		if ( ! SendBlockB( reg, interface, level, command + offset, count, deadline ) )
		{
			return ( 0 );
		}

		offset += count;

		if ( ! last )
		{
			bytes = ReadBlockB( reg, interface, block, 4, "command continuation", deadline, ICCD_B_EXTENDED_POLLS );

			if ( ( bytes != 1 ) || ( block[0] != ICCD_B_CONTINUE ) )
			{
				return ( 0 );
			}
		}
	}

	length = 0;

	for ( ;; )
	{
		remaining = capacity - length;
		requested = MIN( limit, MAX( 4U, remaining + 1 ) );

		bytes = ReadBlockB( reg, interface, block, requested, "extended APDU exchange", deadline, ICCD_B_EXTENDED_POLLS );

		if ( ( bytes < 2 ) || ( (U32) bytes - 1 > remaining ) )
		{
			return ( 0 );
		}

		level = block[0];
		last = level == ( length ? ICCD_B_LAST : ICCD_B_COMPLETE );

		if ( ( ! last ) && ( level != ( length ? ICCD_B_MORE : ICCD_B_FIRST ) ) )
		{
			return ( 0 );
		}

		count = bytes - 1;

		memcpy( reply + length, block + 1, count );

		length += count;

		if ( last )
		{
			return ( length >= 2 ? length : 0 );
		}

		if ( ( length == capacity ) ||
			( ! SendBlockB( reg, interface, ICCD_B_CONTINUE, NULL, 0, deadline ) ) )
		{
			return ( 0 );
		}
	}
}

// --

S32
Legacy_ICCDBExtended( struct USB2_Register *reg, const struct LegacyTarget *target, const char *path )
{
	U8 atr[USB2SMARTCARD_ATR_MAX + 1];
	U8 *command;
	U8 *reply;
	U32 capacity;
	U32 size;
	U32 length;
	U16 interface;
	U16 limit;
	S32 cleanup;

	if ( ! target->ICCDBlockLimit )
	{
		fputs( "ICCD Version B interface does not advertise usable T=1 extended APDU exchange.\n", stderr );

		return ( FALSE );
	}

	command = malloc( USB2SMARTCARD_EXTENDED_COMMAND_MAX + 1 );

	if ( ! command )
	{
		return ( FALSE );
	}

	capacity = ReadExtendedCommand( path, command, &size );

	if ( ! capacity )
	{
		fputs( "The APDU file must contain one valid binary extended command of 7 to 65544 bytes.\n", stderr );

		free( command );

		return ( FALSE );
	}

	reply = malloc( capacity );

	if ( ! reply )
	{
		free( command );

		return ( FALSE );
	}

	interface = target->Interface.IFC_Num;
	limit = MIN( target->ICCDBlockLimit, ICCD_B_CONTROL_MAX );
	length = 0;
	cleanup = FALSE;

	if ( PowerOffB( reg, interface, FALSE ) )
	{
		if ( ActivateB( reg, interface, atr ) )
		{
			length = ExchangeExtendedB( reg, interface, command, size, reply, capacity, limit );

			if ( ! length )
			{
				fputs( "ICCD Version B did not return a complete extended APDU response.\n", stderr );
			}
		}

		cleanup = FinishB( reg, interface );
	}

	if ( length >= 2 )
	{
		PrintAPDUResponse( reply, length );
	}

	free( reply );

	free( command );

	return ( ( length >= 2 ) && ( cleanup ) );
}

// --
S32
Legacy_ICCDAExtended( struct USB2_Register *reg, const struct LegacyTarget *target, const char *path )
{
	U8 atr[USB2SMARTCARD_ATR_MAX];
	U8 *command;
	U8 *reply;
	U32 capacity;
	U32 controller_limit;
	U32 size;
	S32 length;
	S32 cleanup;
	U16 interface;

	if ( ! target->ICCDBlockLimit )
	{
		fputs( "ICCD Version A extended APDU mode or its response size is unavailable.\n", stderr );

		return ( FALSE );
	}

	command = malloc( USB2SMARTCARD_EXTENDED_COMMAND_MAX + 1 );

	if ( ! command )
	{
		return ( FALSE );
	}

	capacity = ReadExtendedCommand( path, command, &size );

	if ( ! capacity )
	{
		fputs( "The APDU file must contain one valid binary extended command.\n", stderr );

		free( command );

		return ( FALSE );
	}

	controller_limit = ControllerLimitA( target );

	if ( ( ! controller_limit ) || ( ( capacity > 2 ) && ( target->ICCDAPDULimit > controller_limit ) ) )
	{
		fputs( "ICCD Version A APDU needs a control transfer larger than the controller supports.\n", stderr );

		free( command );

		return ( FALSE );
	}

	reply = malloc( capacity );

	if ( ! reply )
	{
		free( command );

		return ( FALSE );
	}

	interface = target->Interface.IFC_Num;
	cleanup = FALSE;
	length = 0;

	if ( PowerOffA( reg, interface ) )
	{
		if ( ( PollStatusA( reg, interface, 0 ) == 0x10 ) && ( ReadATRA( reg, interface, atr ) ) )
		{
			length = ExchangeAPDUA( reg, interface, command, size, reply, capacity, target->ICCDAPDULimit,
				MIN( controller_limit, target->ICCDAPDULimit ) );
		}

		cleanup = PowerOffA( reg, interface );

		if ( ! cleanup )
		{
			fputs( "ICCD Version A final power-off could not be confirmed.\n", stderr );
		}
	}
	else
	{
		fputs( "ICCD Version A initial power-off could not be confirmed.\n", stderr );
	}

	if ( length >= 2 )
	{
		PrintAPDUResponse( reply, length );
	}

	free( reply );

	free( command );

	return ( ( length >= 2 ) && ( cleanup ) );
}

// --

static S32
WaitRemovalB( struct USB2_EPResource *resource, U32 seconds )
{
	struct USB2_IORequest *io;

	U8 data[2];
	U64 deadline;
	U64 now;
	S32 error;

	io = resource->IORequests[0];

	if ( ! MonotonicMs( &now ) )
	{
		return ( FALSE );
	}

	deadline = now + (U64) seconds * 1000;

	while ( MonotonicMs( &now ) && ( now < deadline ) )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			return ( TRUE );
		}

		io->io_Command = CMD_READ;
		io->io_Data = data;
		io->io_Length = sizeof( data );
		io->io_AllowShortPackets = TRUE;
		io->io_TimeOut = MIN( 250, deadline - now ) * 1000;

		error = DoIO( (PTR) io );

		io->io_Data = NULL;

		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			return ( TRUE );
		}

		if ( ( error ) && ( error != USB2Err_Host_Timeout ) )
		{
			fprintf( stderr, "ICCD Version B removal watch failed (USB error %ld).\n", (long) error );

			return ( FALSE );
		}

		if ( ( ! MonotonicMs( &now ) ) || ( now >= deadline ) )
		{
			break;
		}

		if ( ( ! error ) && ( io->io_Actual == sizeof( data ) ) && ( data[0] == 0x50 ) && ( data[1] == 2 ) )
		{
			puts( "ICC virtually absent (removal notification)." );

			return ( TRUE );
		}

	}

	fputs( "No ICCD Version B removal notification before the watch deadline.\n", stderr );

	return ( FALSE );
}

// --

S32
Legacy_ICCDBEvent( struct USB2_Register *reg, const struct LegacyTarget *target, U32 watch_seconds )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 atr[USB2SMARTCARD_ATR_MAX + 1];
	U8 data[2];
	U16 interface;
	S32 activated;
	S32 cleanup;
	S32 error;

	if ( ! target->InterruptIn )
	{
		fputs( "ICCD Version B interface has no notification endpoint.\n", stderr );

		return ( FALSE );
	}

	interface = target->Interface.IFC_Num;

	if ( ! PowerOffB( reg, interface, FALSE ) )
	{
		return ( FALSE );
	}

	resource = Legacy_InterruptInput( reg, target );

	if ( ! resource )
	{
		return ( FALSE );
	}

	io = resource->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = sizeof( data );
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = ICCD_POLL_WINDOW_MS * 1000;

	SendIO( (PTR) io );

	activated = ActivateB( reg, interface, atr );

	if ( ( ! activated ) && ( ! CheckIO( (PTR) io ) ) )
	{
		AbortIO( (PTR) io );
	}

	error = WaitIO( (PTR) io );

	if ( ( ! error ) && ( io->io_Actual == sizeof( data ) ) && ( data[0] == 0x50 ) && ( data[1] == 3 ) )
	{
		puts( "ICC present (activation notification)." );
	}
	else
	{
		fputs( "ICCD Version B did not return the activation slot notification.\n", stderr );

		activated = FALSE;
	}

	if ( ( activated ) && ( watch_seconds ) )
	{
		activated = WaitRemovalB( resource, watch_seconds );
	}

	USB2_EPRes_Release( resource );

	cleanup = FinishB( reg, interface );

	return ( ( activated ) && ( cleanup ) );
}

// --
