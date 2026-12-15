
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <devices/usb2mixer.h>
#include <stdlib.h>
#include <strings.h>

// --

static BOOL
ParseNumber( const char *text, U32 *value, U32 min, U32 max )
{
	char *end;
	unsigned long parsed;

	parsed = strtoul( text, & end, 10 );

	if ( ( text[0] < '0' ) || ( text[0] > '9' ) || ( *end ) || ( parsed < min ) || ( parsed > max ) )
	{
		return ( FALSE );
	}

	*value = parsed;

	return ( TRUE );
}

// --

static S32
WaitForMixer( struct USB2Mixer *client, U32 interests )
{
	struct USB2MixerEvent event;

	U32 mask;
	S32 result;

	result = USB2Mixer_BeginWait( client, interests, NULL );

	if ( result != USB2_MIXER_OK )
	{
		return ( result );
	}

	mask = USB2Mixer_WaitMask( client ) | SIGBREAKF_CTRL_C;

	while( ( result = USB2Mixer_FinishWait( client, & event ) ) == USB2_MIXER_RETRY )
	{
		if ( Wait( mask ) & SIGBREAKF_CTRL_C )
		{
			SetSignal( SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C );

			return ( USB2_MIXER_OK );
		}
	}

	return ( result );
}

// --

static S32
PlayTone( struct USB2Mixer *client, U32 frequency, U32 seconds, U32 rate )
{
	S16 (*samples)[2];
	U32 phase;
	U32 remaining;
	U32 frames;
	U32 frame;
	U32 accepted;
	U32 used;
	S32 sample;
	S32 result;

	samples = AllocVecTags( USB2_MIXER_MAX_WRITE_FRAMES * sizeof( samples[0] ), TAG_END );

	if ( ! samples )
	{
		return ( USB2_MIXER_NO_MEMORY );
	}

	phase = 0;
	remaining = rate * seconds;
	frames = 0;
	used = 0;

	while ( ( remaining ) && ( ! ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) ) )
	{
		if ( used == frames )
		{
			used = 0;
			frames = MIN( remaining, USB2_MIXER_MAX_WRITE_FRAMES );

			for( frame = 0; frame < frames; frame++ )
			{
				sample = (S32) ( phase * 12000U / rate ) - 6000;
				sample = 3000 - abs( sample );
				phase += frequency;

				if ( phase >= rate )
				{
					phase -= rate;
				}

				samples[frame][0] = sample;
				samples[frame][1] = sample;
			}
		}

		result = USB2Mixer_Queue( client, samples[used], frames - used, & accepted );

		if ( result == USB2_MIXER_OK )
		{
			used += accepted;
			remaining -= accepted;
		}
		else if ( ( result == USB2_MIXER_RETRY ) || ( result == USB2_MIXER_UNAVAILABLE ) )
		{
			result = WaitForMixer( client, USB2_MIXER_WAIT_WRITABLE );

			if ( result != USB2_MIXER_OK )
			{
				goto bailout;
			}
		}
		else
		{
			goto bailout;
		}
	}

	while ( ! ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) )
	{
		result = USB2Mixer_Drain( client );

		if ( result != USB2_MIXER_RETRY )
		{
			goto bailout;
		}

		result = WaitForMixer( client, USB2_MIXER_WAIT_DRAIN );

		if ( result != USB2_MIXER_OK )
		{
			goto bailout;
		}
	}

	result = USB2_MIXER_OK;

bailout:
	FreeVec( samples );

	return ( result );
}

// --

static S32
ListOutputs( void )
{
	struct USB2MixerOutput outputs[8];

	U32 count;
	U32 index;
	S32 result;

	result = USB2Mixer_ListOutputs( outputs, sizeof( outputs ) / sizeof( outputs[0] ), & count );

	if ( result != USB2_MIXER_OK )
	{
		Printf( "Could not list mixer outputs (result %ld).\n", result );

		return ( RETURN_FAIL );
	}

	for( index = 0; index < MIN( count, sizeof( outputs ) / sizeof( outputs[0] ) ); index++ )
	{
		Printf( "%s (%lu Hz, %lu-bit PCM)\n  %s\n",
			outputs[index].Name, outputs[index].Rate, outputs[index].Bits, outputs[index].ID );
	}

	return ( RETURN_OK );
}

// --

int
main( int argc, char **argv )
{
	struct USB2Mixer *client;
	struct USB2MixerRoute route;
	struct USB2MixerProgress progress;

	U32 frequency;
	U32 seconds;
	U32 rate;
	U32 tries;
	S32 result;

	if ( ( argc == 2 ) && ( ! strcasecmp( argv[1], "LIST" ) ) )
	{
		return ( ListOutputs() );
	}

	rate = 48000;

	if ( ( argc < 5 ) || ( argc > 7 ) || ( ! ParseNumber( argv[3], & frequency, 20, 4000 ) ) ||
		( ! ParseNumber( argv[4], & seconds, 1, 60 ) ) ||
		( ( argc >= 6 ) && ( ! ParseNumber( argv[5], & rate, 8000, 192000 ) ) ) )
	{
		Printf( "Usage: USB2MixTone <app ID> <name> <frequency> <seconds> [rate [output ID]]\n" );
		Printf( "       USB2MixTone LIST\n" );

		return ( RETURN_FAIL );
	}

	result = USB2Mixer_Open( & client, argv[1], argv[2], rate );

	if ( result != USB2_MIXER_OK )
	{
		Printf( "Could not open mixer stream (result %ld).\n", result );

		return ( RETURN_FAIL );
	}

	if ( argc == 7 )
	{
		for( tries = 0; tries < 250; tries++ )
		{
			result = USB2Mixer_SelectOutput( client, argv[6] );

			if ( result != USB2_MIXER_RETRY )
			{
				break;
			}

			Delay( 1 );
		}
	}

	if ( result == USB2_MIXER_OK )
	{
		result = USB2Mixer_GetRoute( client, & route );
	}

	if ( result == USB2_MIXER_OK )
	{
		Printf( "%s: %s\n", argv[2], route.Active[0] ? route.Active : "waiting for output" );

		result = PlayTone( client, frequency, seconds, rate );
	}

	if ( USB2Mixer_GetProgress( client, & progress ) == USB2_MIXER_OK )
	{
		Printf( "%lu of %lu source frames completed. Underruns: %lu.\n",
			(U32) progress.Completed, (U32) progress.Accepted, progress.Underruns );
	}

	USB2Mixer_Close( client );

	if ( result != USB2_MIXER_OK )
	{
		Printf( "Mixer playback ended with result %ld.\n", result );

		return ( result == USB2_MIXER_DROPPED ? RETURN_WARN : RETURN_FAIL );
	}

	return ( RETURN_OK );
}
