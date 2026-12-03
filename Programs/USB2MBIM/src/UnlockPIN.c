
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"
#include <stdio.h>

// --

#define MBIM_PIN_TYPE_PIN1 2U
#define MBIM_PIN_OPERATION_ENTER 0U
#define MBIM_PIN_ATTEMPTS_UNKNOWN 0xffffffffU

// --

static U32
ReadPIN( U8 *text )
{
	BPTR input;
	U32 digits;
	U32 excess;
	U8 key;
	BOOL entered;

	input = Input();

	if ( ( ! IsInteractive( input ) ) || ( ! IsInteractive( Output() ) ) || ( ! SetMode( input, 1 ) ) )
	{
		Printf( "PIN entry requires an interactive Shell.\n" );

		return ( 0 );
	}

	if ( ( fputs( "Modem PIN1 (hidden): ", stdout ) == EOF ) || ( fflush( stdout ) == EOF ) )
	{
		SetMode( input, 0 );

		return ( 0 );
	}

	digits = 0;
	excess = 0;
	entered = FALSE;

	while( ( ! ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) ) && ( Read( input, &key, 1 ) == 1 ) )
	{
		if ( ( key == '\r' ) || ( key == '\n' ) )
		{
			entered = TRUE;

			break;
		}

		if ( ( key == 3 ) || ( key == 27 ) || ( key == 0x9b ) )
		{
			break;
		}

		if ( ( key == 8 ) || ( key == 127 ) )
		{
			if ( excess )
			{
				excess--;
			}
			else if ( digits )
			{
				text[--digits * 2] = 0;
			}
		}
		else if ( ( key >= '0' ) && ( key <= '9' ) && ( digits < MBIM_PIN_MAX_DIGITS ) && ( ! excess ) )
		{
			text[digits++ * 2] = key;
		}
		else
		{
			excess++;
		}
	}

	if ( ! SetMode( input, 0 ) )
	{
		entered = FALSE;
	}

	puts( "" );

	if ( ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) ||
		( ! entered ) || ( digits < 4 ) || ( excess ) )
	{
		Printf( "Enter four to eight numeric digits. No PIN was submitted.\n" );

		return ( 0 );
	}

	return ( digits );
}

// --

static BOOL
IsPINInfo( const U8 *buffer, U32 length )
{
	return ( ( length == MBIM_COMMAND_HEADER + MBIM_PIN_INFO_SIZE ) &&
		( Get32( buffer + 44 ) == MBIM_PIN_INFO_SIZE ) &&
		( Get32( buffer + MBIM_COMMAND_HEADER + 4 ) <= 1 ) );
}

// --

BOOL
MBIM_UnlockPIN( struct Session *session, U8 *buffer )
{
	volatile U8 *secret;
	const U8 *state;

	U8 info[MBIM_PIN_SET_HEADER + 2 * MBIM_PIN_MAX_DIGITS];
	U32 digits;
	U32 attempts;
	U32 length;
	U32 status;
	U32 index;
	BOOL accepted;

	length = MBIM_PinCommand( session, buffer, NULL, 0, NULL );

	if ( ! IsPINInfo( buffer, length ) )
	{
		return ( FALSE );
	}

	state = buffer + MBIM_COMMAND_HEADER;

	if ( ! Get32( state + 4 ) )
	{
		Printf( "The modem is already unlocked.\n" );

		return ( TRUE );
	}

	attempts = Get32( state + 8 );

	if ( ( Get32( state ) != MBIM_PIN_TYPE_PIN1 ) || ( ! attempts ) )
	{
		Printf( "The modem does not accept a PIN1 unlock in its current state.\n" );

		return ( FALSE );
	}

	if ( attempts != MBIM_PIN_ATTEMPTS_UNKNOWN )
	{
		Printf( "Remaining PIN1 attempts: %lu\n", (unsigned long) attempts );
	}

	memset( info, 0, sizeof( info ) );

	digits = ReadPIN( info + MBIM_PIN_SET_HEADER );

	length = 0;
	status = 0;

	if ( digits )
	{
		Put32( info, MBIM_PIN_TYPE_PIN1 );

		Put32( info + 4, MBIM_PIN_OPERATION_ENTER );

		Put32( info + 8, MBIM_PIN_SET_HEADER );

		Put32( info + 12, 2 * digits );

		length = MBIM_PinCommand( session, buffer, info, MBIM_PIN_SET_HEADER + ( ( 2 * digits + 3 ) & ~3U ), &status );
	}

	secret = info;

	for( index = 0; index < sizeof( info ); index++ )
	{
		secret[index] = 0;
	}

	if ( ! digits )
	{
		return ( FALSE );
	}

	accepted = ( length ) && ( ! status );

	if ( status )
	{
		Printf( "The modem rejected PIN1 (MBIM status %lu).\n", (unsigned long) status );
	}
	else if ( ! accepted )
	{
		Printf( "The modem did not confirm the PIN1 request.\n" );
	}

	length = MBIM_PinCommand( session, buffer, NULL, 0, NULL );

	if ( ! IsPINInfo( buffer, length ) )
	{
		Printf( "PIN1 state unavailable. Use pin-state before trying again.\n" );

		return ( FALSE );
	}

	if ( Get32( state + 4 ) )
	{
		Printf( "The modem is still locked (MBIM PIN type %lu).\n", (unsigned long) Get32( state ) );

		attempts = Get32( state + 8 );

		if ( attempts != MBIM_PIN_ATTEMPTS_UNKNOWN )
		{
			Printf( "Remaining attempts: %lu\n", (unsigned long) attempts );
		}

		return ( FALSE );
	}

	Printf( "The modem reports an unlocked state.\n" );

	return ( accepted );
}

// --
