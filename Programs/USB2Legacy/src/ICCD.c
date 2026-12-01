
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

static S32
ReadyForATR( struct USB2_Register *reg, U16 interface )
{
	U32 attempt;
	U8 status;

	for ( attempt = 0; attempt < 100; attempt++ )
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

S32
Legacy_ICCDAtr( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	U8 atr[USB2SMARTCARD_ATR_MAX];
	U32 idx;
	S32 actual;
	S32 cleanup;
	S32 valid;
	U16 interface;

	interface = target->Interface.IFC_Num;

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x63, 0, interface, NULL, 0 ) != 0 )
	{
		fputs( "ICCD Version A initial power-off could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	if ( ! ReadyForATR( reg, interface ) )
	{
		fputs( "ICCD Version A did not become ready to send the ATR.\n", stderr );

		return ( FALSE );
	}

	actual = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x62, 0, interface, atr, sizeof( atr ) );

	cleanup = Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x63, 0, interface, NULL, 0 );

	valid = ( actual >= 0 ) && ( ValidATR( atr, actual ) );

	if ( valid )
	{
		fputs( "ICC ATR", stdout );

		for ( idx = 0; idx < (U32) actual; idx++ )
		{
			printf( " %02X", (unsigned) atr[idx] );
		}

		putchar( '\n' );
	}
	else
	{
		fputs( "ICCD Version A activation did not return a valid ATR.\n", stderr );
	}

	if ( cleanup != 0 )
	{
		fputs( "ICCD Version A final power-off could not be confirmed.\n", stderr );
	}

	return ( ( valid ) && ( cleanup == 0 ) );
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

S32
Legacy_ICCDPowerOffStatus( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	static const char * const states[] = { "active", "inactive", "virtually absent" };

	U8 reply[3];
	U8 state;
	U8 outcome;

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x63, 0, target->Interface.IFC_Num, NULL, 0 ) != 0 )
	{
		fputs( "ICCD Version B power-off could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		0x81, 0, target->Interface.IFC_Num, reply, sizeof( reply ) ) != sizeof( reply ) )
	{
		fputs( "ICCD Version B power-off sent, but slot status could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	state = reply[0] & 3;
	outcome = reply[0] >> 6;

	if ( ( state >= sizeof( states ) / sizeof( *states ) ) || ( outcome > 1 ) || ( reply[0] & 0x3c ) ||
		( reply[2] ) || ( ( ! outcome ) && ( reply[1] ) ) )
	{
		fputs( "ICCD Version B power-off sent, but the slot status reply is malformed.\n", stderr );

		return ( FALSE );
	}

	printf( "ICC %s, power-off %s (status 0x%02X, error 0x%02X)\n", states[state],
		outcome ? "failed" : "completed", (unsigned) reply[0], (unsigned) reply[1] );

	return ( ! outcome );
}

// --
