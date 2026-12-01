
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include <interfaces/usb2smartcard.h>
#include <proto/dos.h>
#include <time.h>

// --

#define ICCD_POLL_WINDOW_MS 5000U
#define ICCD_A_POLL_LIMIT 100U
#define ICCD_B_POLL_LIMIT 32U
#define ICCD_B_EXTENDED_WINDOW_MS 30000U
#define ICCD_B_CONTROL_MAX 4096U
#define ICCD_B_COMPLETE 0x00
#define ICCD_B_FIRST 0x01
#define ICCD_B_LAST 0x02
#define ICCD_B_MORE 0x03
#define ICCD_B_CONTINUE 0x10
#define ICCD_DOS_TICK_MS 20U
#define ICCD_B_EXTENDED_POLLS ( ICCD_B_EXTENDED_WINDOW_MS / ICCD_DOS_TICK_MS + 1U )

// --

static S32
ValidATR( const U8 *atr, U32 size )
{
	U32 idx;
	U32 historical;
	U8 interfaces;
	U8 checksum;
	U8 protocol;
	U8 next;
	S32 first;

	if ( ( size < 2 ) || ( ( atr[0] != 0x3b ) && ( atr[0] != 0x3f ) ) )
	{
		return ( FALSE );
	}

	idx = 2;
	historical = atr[1] & 15;
	interfaces = atr[1] >> 4;
	protocol = 0;
	first = TRUE;

	while( interfaces )
	{
		idx += ( interfaces & 1 ) + ( ( interfaces >> 1 ) & 1 ) + ( ( interfaces >> 2 ) & 1 );

		if ( idx > size )
		{
			return ( FALSE );
		}

		if ( ! ( interfaces & 8 ) )
		{
			break;
		}

		if ( idx == size )
		{
			return ( FALSE );
		}

		interfaces = atr[idx] >> 4;
		next = atr[idx] & 15;
		idx++;

		if ( ( next < protocol ) || ( ( first ) && ( next == 15 ) ) )
		{
			return ( FALSE );
		}

		first = FALSE;
		protocol = next;
	}

	if ( size - idx != historical + ( protocol != 0 ) )
	{
		return ( FALSE );
	}

	if ( protocol )
	{
		checksum = 0;

		for ( idx = 1; idx < size; idx++ )
		{
			checksum ^= atr[idx];
		}

		return ( ! checksum );
	}

	return ( TRUE );
}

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
PollStatusA( struct USB2_Register *reg, U16 interface )
{
	U64 start;
	U64 now;
	U32 attempt;
	U32 timeout;
	U8 status;

	if ( ! MonotonicMs( &start ) )
	{
		return ( -1 );
	}

	for ( attempt = 0; attempt < ICCD_A_POLL_LIMIT; attempt++ )
	{
		if ( ( ! MonotonicMs( &now ) ) || ( now - start >= ICCD_POLL_WINDOW_MS ) )
		{
			break;
		}

		timeout = ( ICCD_POLL_WINDOW_MS - ( now - start ) ) * 1000U;

		if ( ( Legacy_ControlTimeout( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0xa0, 0, interface, &status, 1, MIN( timeout, LEGACY_TIMEOUT ) ) != 1 ) ||
			( ! MonotonicMs( &now ) ) || ( now - start >= ICCD_POLL_WINDOW_MS ) )
		{
			break;
		}

		if ( ( status & 0xf0 ) != 0x40 )
		{
			return ( status );
		}

		Delay( 1 );
	}

	return ( -1 );
}

// --

static S32
ReadyForATR( struct USB2_Register *reg, U16 interface )
{
	U32 attempt;
	U8 status;

	for ( attempt = 0; attempt < ICCD_A_POLL_LIMIT; attempt++ )
	{
		if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0xa0, 0, interface, &status, 1 ) != 1 )
		{
			break;
		}

		if ( status == 0x10 )
		{
			return ( TRUE );
		}

		if ( ( status & 0xf0 ) != 0x40 )
		{
			break;
		}

		Delay( 1 );
	}

	return ( FALSE );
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

	if ( ( actual < 0 ) || ( actual > USB2SMARTCARD_ATR_MAX ) || ( ! ValidATR( atr, actual ) ) )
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

	if ( ! ReadyForATR( reg, interface ) )
	{
		fputs( "ICCD Version A did not become ready to send the ATR.\n", stderr );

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

		if ( report )
		{
			return ( FALSE );
		}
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

	actual = ReadBlockB( reg, interface, reply, capacity, phase, now + ICCD_POLL_WINDOW_MS, ICCD_B_POLL_LIMIT );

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

	if ( ! ValidATR( reply + 1, length ) )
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

static S32
ExchangeAPDUA( struct USB2_Register *reg, U16 interface, U8 *command, U16 size, U8 *reply, U16 limit, U16 expected )
{
	U16 capacity;
	U16 minimum;
	S32 status;
	S32 length;

	if ( PollStatusA( reg, interface ) != 0 )
	{
		fputs( "ICCD Version A did not become ready to accept the APDU.\n", stderr );

		return ( 0 );
	}

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x65, 0, interface, command, size ) != size )
	{
		fputs( "ICCD Version A APDU transfer could not be confirmed.\n", stderr );

		return ( 0 );
	}

	status = PollStatusA( reg, interface );

	if ( status == 0x20 )
	{
		capacity = 2;
		minimum = 2;
	}
	else if ( ( status == 0x10 ) && ( expected ) )
	{
		// ICCD Table 6.2-5 and Figure 6.2-2 use the descriptor maximum for the full R-APDU.
		capacity = limit;
		minimum = 3;
	}
	else
	{
		if ( status >= 0 )
		{
			fprintf( stderr, "ICCD Version A APDU status 0x%02X does not indicate a complete short response.\n", (unsigned) status );
		}
		else
		{
			fputs( "Could not read ICCD Version A APDU completion status.\n", stderr );
		}

		return ( 0 );
	}

	length = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x6f, 0, interface, reply, capacity );

	if ( ( length < minimum ) || ( length > capacity ) || ( length - 2 > expected ) )
	{
		fputs( "ICCD Version A did not return a complete short APDU response.\n", stderr );

		return ( 0 );
	}

	return ( length );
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

	if ( target->ICCDAPDULimit < USB2SMARTCARD_APDU_MAX )
	{
		fputs( "ICCD Version A interface does not advertise a usable T=1 short APDU mode.\n", stderr );

		return ( FALSE );
	}

	reply = malloc( target->ICCDAPDULimit );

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
		status = PollStatusA( reg, interface );

		if ( status == 0x10 )
		{
			if ( ReadATRA( reg, interface, atr ) )
			{
				length = ExchangeAPDUA( reg, interface, command, size, reply, target->ICCDAPDULimit, expected );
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

S32
Legacy_ICCDBAPDU( struct USB2_Register *reg, const struct LegacyTarget *target, const char *text )
{
	U8 command[USB2SMARTCARD_APDU_MAX];
	U8 reply[USB2SMARTCARD_APDU_RESPONSE_MAX + 1];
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

	// Reserve at least four bytes for a reader status reply.
	capacity = MAX( 4, expected + 3 );

	if ( ! PowerOffB( reg, interface, FALSE ) )
	{
		return ( FALSE );
	}

	if ( ActivateB( reg, interface, reply ) )
	{
		if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
			0x65, 0, interface, command, size ) == size )
		{
			length = ReadDataB( reg, interface, reply, capacity, "APDU exchange" );

			if ( ( length < 2 ) || ( length - 2 > expected ) )
			{
				length = 0;

				fputs( "ICCD Version B did not return a complete short APDU response.\n", stderr );
			}
		}
		else
		{
			fputs( "ICCD Version B APDU transfer could not be confirmed.\n", stderr );
		}
	}

	cleanup = FinishB( reg, interface );

	if ( length >= 2 )
	{
		PrintAPDUResponse( reply + 1, length );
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
		fprintf( stderr, "Could not open ICCD Version B APDU file %s.\n", path );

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
