
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "MixTest.h"
#include "../Common/Wav.h"
#include "WavFile.h"

// --

BOOL
Mix_Send( struct MixMessage *message )
{
	if ( ( message->Operation == MIX_STATUS_ALL ) ? Mix_StatusExchange( message ) : Mix_Exchange( message ) )
	{
		return ( TRUE );
	}

	Printf( "The usb2audio.device playback mixer is unavailable.\n" );

	return ( FALSE );
}

// --

const char *
Mix_ErrorText( S32 error )
{
	switch( error )
	{
		case MIX_UNAVAILABLE: return ( "The selected output is unavailable." );
		case MIX_BUSY: return ( "The stream or output is already in use." );
		case MIX_DROPPED: return ( "Some audio was discarded or failed during playback." );
		case MIX_SHUTDOWN: return ( "The mixer server stopped." );
		case MIX_STALE: return ( "The mixer stream expired or the server restarted." );
		case MIX_SUPERSEDED: return ( "A newer selection replaced this output request." );
		default: return ( "The mixer rejected the request." );
	}
}

// --

static void
Mix_ReportError( S32 error )
{
	Printf( "%s\n", Mix_ErrorText( error ) );
}

// --

static BOOL
Mix_Control( struct MixMessage *message )
{
	if ( ! Mix_Send( message ) )
	{
		return ( FALSE );
	}

	if ( message->Result != MIX_OK )
	{
		Mix_ReportError( message->Result );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
Mix_SendSamples( struct MixExtendedMessage *request, const S16 *samples, U32 frames )
{
	struct MixMessage *message;

	BOOL waiting;
	U32 accepted;

	message = & request->Message;
	waiting = FALSE;

	while ( ( frames ) && ( ! ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) ) )
	{
		if ( ! Mix_ExchangeSamples( request, samples, frames ) )
		{
			Mix_ReportError( MIX_SHUTDOWN );

			return ( RETURN_FAIL );
		}

		if ( message->Result == MIX_OK )
		{
			accepted = message->Accepted;

			if ( ( ! accepted ) || ( accepted > frames ) )
			{
				return ( RETURN_FAIL );
			}

			waiting = FALSE;
			frames -= accepted;
			samples += accepted * MIX_CHANNELS;
		}
		else if ( ( message->Result == MIX_RETRY ) || ( message->Result == MIX_UNAVAILABLE ) )
		{
			if ( ( ! waiting ) && ( message->Result == MIX_UNAVAILABLE ) )
			{
				Printf( "Waiting for output. Ctrl-C stops this stream.\n" );

				waiting = TRUE;
			}

			message->Operation = MIX_CLIENT_WAIT;
			message->Value = USB2_MIXER_WAIT_WRITABLE;

			if ( ! Mix_Control( message ) )
			{
				return ( RETURN_FAIL );
			}
		}
		else
		{
			Mix_ReportError( message->Result );

			return ( RETURN_FAIL );
		}
	}

	return ( frames ? RETURN_WARN : RETURN_OK );
}

// --

static S32
Mix_EndStream( struct MixMessage *message, S32 result )
{
	if ( result == RETURN_OK )
	{
		message->Operation = MIX_DRAIN;

		while ( ! ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) )
		{
			if ( ! Mix_Send( message ) )
			{
				return ( RETURN_FAIL );
			}

			if ( message->Result != MIX_RETRY )
			{
				if ( message->Result != MIX_OK )
				{
					Mix_ReportError( message->Result );

					result = ( message->Result == MIX_DROPPED ) ? RETURN_WARN : RETURN_FAIL;
				}

				break;
			}

			message->Operation = MIX_CLIENT_WAIT;
			message->Value = USB2_MIXER_WAIT_DRAIN;

			if ( ! Mix_Control( message ) )
			{
				return ( RETURN_FAIL );
			}

			message->Operation = MIX_DRAIN;
		}
	}

	message->Operation = MIX_STOP;

	if ( ! Mix_Control( message ) )
	{
		return ( RETURN_FAIL );
	}

	return ( result );
}

// --

static S32
Mix_Tone( struct MixExtendedMessage *request, U32 seconds )
{
	struct MixMessage *message;

	S16 *samples;
	S32 sample;
	U32 phase;
	U32 frequency;
	U32 frame;
	U32 remaining;
	U32 frames;
	U32 maximum;
	S32 result;

	samples = AllocVecTags( MIX_EXTENDED_FRAMES * MIX_FRAME_BYTES, TAG_END );

	if ( ! samples )
	{
		return ( RETURN_FAIL );
	}

	message = & request->Message;

	memset( & message->Data.Client, 0, sizeof( message->Data.Client ) );

	memcpy( message->Data.Client.Name, "Tone 1", sizeof( "Tone 1" ) );

	message->Data.Client.Name[5] = '1' + message->Stream;
	message->Operation = MIX_START;

	if ( ! Mix_Control( message ) )
	{
		FreeVec( samples );

		return ( RETURN_FAIL );
	}

	phase = 0;
	frequency = 440 + message->Stream * 220;
	remaining = message->Rate * seconds;
	maximum = ( message->Value == MIX_EXTENDED_FRAMES ) ? MIX_EXTENDED_FRAMES : MIX_MESSAGE_FRAMES;
	result = RETURN_OK;

	while ( ( remaining ) && ( result == RETURN_OK ) )
	{
		frames = MIN( maximum, remaining );

		for( frame = 0; frame < frames; frame++ )
		{
			// Use a quiet triangle wave so both tones can play without clipping.
			sample = (S32) ( phase * 12000U / message->Rate ) - 6000;
			sample = 3000 - abs( sample );
			phase += frequency;

			if ( phase >= message->Rate )
			{
				phase -= message->Rate;
			}

			samples[frame * MIX_CHANNELS] = sample;
			samples[frame * MIX_CHANNELS + 1] = sample;
		}

		remaining -= frames;

		result = Mix_SendSamples( request, samples, frames );
	}

	FreeVec( samples );

	return ( Mix_EndStream( message, result ) );
}

// --

static S32
Mix_Wav( struct MixExtendedMessage *request, const char *path )
{
	struct AudioWavLayout wav;
	struct MixMessage *message;

	BPTR file;
	S16 *data;
	const U8 *samples;
	S16 left;
	S16 right;
	U32 frame;
	U32 position;
	U32 frames;
	U32 bytes;
	U32 maximum;
	S32 result;

	data = NULL;

	file = Audio_TestOpenWav( path, & wav );

	if ( ! file )
	{
		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	if ( wav.Channels > MIX_CHANNELS )
	{
		Printf( "The mixer accepts mono and stereo WAV files.\n" );

		goto bailout;
	}

	if ( ( wav.Rate < MIX_MIN_RATE ) || ( wav.Rate > MIX_MAX_RATE ) )
	{
		Printf( "The WAV sample rate must be between %lu and %lu Hz.\n", MIX_MIN_RATE, MIX_MAX_RATE );

		goto bailout;
	}

	data = AllocVecTags( MIX_EXTENDED_FRAMES * MIX_FRAME_BYTES, TAG_END );

	if ( ! data )
	{
		goto bailout;
	}

	message = & request->Message;

	memset( & message->Data.Client, 0, sizeof( message->Data.Client ) );

	strncpy( message->Data.Client.Name, FilePart( path ), sizeof( message->Data.Client.Name ) - 1 );

	message->Data.Client.Name[sizeof( message->Data.Client.Name ) - 1] = 0;
	message->Rate = wav.Rate;
	message->Operation = MIX_START;

	if ( ! Mix_Control( message ) )
	{
		goto bailout;
	}

	position = 0;
	maximum = ( message->Value == MIX_EXTENDED_FRAMES ) ? MIX_EXTENDED_FRAMES : MIX_MESSAGE_FRAMES;
	result = RETURN_OK;

	while( ( position < wav.Frames ) && ( result == RETURN_OK ) )
	{
		frames = MIN( maximum, wav.Frames - position );
		bytes = frames * wav.Channels * 2;

		if ( ! Audio_TestReadWav( file, (U8 *) data, bytes ) )
		{
			Printf( "Could not read the remaining PCM data from %s.\n", path );

			result = RETURN_FAIL;
			break;
		}

		// Expanding mono in reverse keeps its unread bytes in the message buffer.
		samples = (const U8 *) data + bytes;

		for( frame = frames; frame; frame-- )
		{
			samples -= wav.Channels * 2;
			left = (S16) ( samples[0] | ( (U16) samples[1] << 8 ) );
			right = ( wav.Channels == 2 ) ? (S16) ( samples[2] | ( (U16) samples[3] << 8 ) ) : left;
			data[( frame - 1 ) * MIX_CHANNELS] = left;
			data[( frame - 1 ) * MIX_CHANNELS + 1] = right;
		}

		position += frames;

		result = Mix_SendSamples( request, data, frames );
	}

	result = Mix_EndStream( message, result );

bailout:
	if ( data )
	{
		FreeVec( data );
	}

	Close( file );

	return ( result );
}

// --

static const char *
Mix_RouteName( U32 route, const char *follow )
{
	static const char * const names[MIX_OUTPUTS] = { "A", "B", "C", "D" };

	return ( ( route ) && ( route <= MIX_OUTPUTS ) ? names[route - 1] : follow );
}

// --

static void
Mix_PrintStatus( const struct MixStatus *status )
{
	const struct MixOutputStatus *output;
	const struct MixOutputProgress *progress;
	const struct MixStreamStatus *stream;

	char counters[160];
	const char *state;
	U32 index;

	Printf( "Mixer default: %s, master %lu%%, on loss: %s%s\n",
		Mix_RouteName( status->Default, "Automatic" ), status->Master, status->PauseOnLoss ? "pause" : "fallback",
		status->Discover ? ", discovering new outputs" : "" );

	Printf( "Current system output: %s.\n", Mix_RouteName( status->ActiveDefault, "waiting" ) );

	if ( status->PausedDefault )
	{
		Printf( "Default streams waiting for output %s.\n", Mix_RouteName( status->PausedDefault, "" ) );
	}

	for( index = 0; index < MIX_OUTPUTS; index++ )
	{
		output = Mix_StatusOutput( status, index );

		if ( ! output->ID[0] )
		{
			continue;
		}

		switch( output->State )
		{
			case MIX_READY: state = "ready"; break;
			case MIX_IDLE: state = "idle, released"; break;
			case MIX_OPENING: state = "opening"; break;
			case MIX_STARTING: state = "checking playback"; break;
			case MIX_RETIRING: state = "stopping"; break;
			case MIX_CLOSING: state = "releasing"; break;
			case MIX_OPEN_TIMED_OUT: state = "open timed out"; break;
			default: state = ( output->Error == IOERR_UNITBUSY ) ? "in use" : "unavailable"; break;
		}

		Printf( "Output %s: %s, %s, %lu Hz, %lu-bit PCM, error %ld, short writes %lu\n  %s\n",
			Mix_RouteName( index + 1, "" ), output->Name, state,
			output->Rate, output->Bits, output->Error, output->ShortWrites, output->ID );

		progress = & status->OutputProgress[index];

		if ( progress->Submitted )
		{
			snprintf( counters, sizeof( counters ), "  Backend frames: %llu of %llu transferred. USB gaps reported: %lu (%llu us).\n",
				(unsigned long long) progress->Completed, (unsigned long long) progress->Submitted,
				(unsigned long) progress->Gaps, (unsigned long long) progress->GapUS );

			Printf( "%s", counters );
		}
	}

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		stream = & status->Streams[index];

		Printf( "Stream %lu (%s): route %s, output %s, gain %lu%%%s, %lu Hz, queued %lu, in-flight %lu\n",
			index + 1, stream->Name[0] ? stream->Name : "idle", Mix_RouteName( stream->Selected, "default" ),
			Mix_RouteName( stream->Active, "waiting" ), stream->Gain, stream->Muted ? " muted" : "",
			stream->Rate, stream->Frames, stream->InFlight );

		if ( ( stream->AcceptedFrames ) || ( stream->FailedWrites ) )
		{
			snprintf( counters, sizeof( counters ), "  Source frames: accepted %llu, completed %llu, discarded %llu, failed %llu\n",
				(unsigned long long) stream->AcceptedFrames, (unsigned long long) stream->CompletedFrames,
				(unsigned long long) stream->DiscardedFrames, (unsigned long long) stream->FailedFrames );

			Printf( "%s  Underruns: %lu\n", counters, stream->Underruns );
		}
	}
}

// --

static BOOL
Mix_ParseNumber( const char *text, U32 *value, U32 min, U32 max )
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

static BOOL
Mix_ParseRoute( const char *text, const char *follow, U32 *route )
{
	S32 letter;

	letter = toupper( (U8) text[0] );

	if ( ( letter >= 'A' ) && ( letter < 'A' + (S32) MIX_OUTPUTS ) && ( ! text[1] ) )
	{
		*route = letter - 'A' + 1U;
	}
	else if ( ( follow ) && ( ! strcasecmp( text, follow ) ) )
	{
		*route = MIX_FOLLOW;
	}
	else
	{
		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
Mix_ChangeRoute( struct MixMessage *message )
{
	U32 tries;

	for( tries = 0; tries < 250; tries++ )
	{
		if ( ! Mix_Send( message ) )
		{
			return ( RETURN_FAIL );
		}

		if ( message->Result == MIX_OK )
		{
			return ( RETURN_OK );
		}

		if ( message->Result != MIX_RETRY )
		{
			Mix_ReportError( message->Result );

			return ( RETURN_FAIL );
		}

		if ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C )
		{
			return ( RETURN_WARN );
		}

		Delay( 1 );
	}

	Printf( "The destination did not become ready. Playback remains on its previous route.\n" );

	return ( RETURN_FAIL );
}

// --

static S32
Mix_Command( struct MixExtendedMessage *request, int argc, char **argv )
{
	struct MixMessage *message;

	U32 stream;
	U32 seconds;

	message = & request->Message;

	if ( ( argc == 3 ) && ( ! strcasecmp( argv[2], "SHUTDOWN" ) ) )
	{
		message->Operation = MIX_STOP_SERVER;

		return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
	}

	if ( ( argc == 3 ) && ( ( ! strcasecmp( argv[2], "PREFS" ) ) || ( ! strcasecmp( argv[2], "VOLUME" ) ) ) )
	{
		return ( Mix_Preferences( message, ! strcasecmp( argv[2], "VOLUME" ) ) );
	}

	if ( ( ( argc == 3 ) || ( argc == 4 ) ) && ( ! strcasecmp( argv[2], "TEST" ) ) &&
		( ( argc == 3 ) || ( Mix_ParseRoute( argv[3], "DEFAULT", & message->Value ) ) ) )
	{
		message->Operation = MIX_TEST_SOUND;

		return ( Mix_ChangeRoute( message ) );
	}

	if ( ( argc == 3 ) && ( ( ! strcasecmp( argv[2], "STATUS" ) ) || ( ! strcasecmp( argv[2], "SAVE" ) ) ) )
	{
		message->Operation = MIX_STATUS_ALL;

		if ( Mix_Control( message ) )
		{
			if ( ! strcasecmp( argv[2], "SAVE" ) )
			{
				if ( ! Mix_SaveConfig( &message->Data.Status ) )
				{
					return ( RETURN_FAIL );
				}

				if ( message->Data.Status.ControlsVersion == 1 )
				{
					message->Operation = MIX_SAVE_MASTER;

					return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
				}

				return ( RETURN_OK );
			}

			Mix_PrintStatus( & message->Data.Status );

			return ( RETURN_OK );
		}

		return ( RETURN_FAIL );
	}

	if ( ( argc == 4 ) && ( ! strcasecmp( argv[2], "DEFAULT" ) ) &&
		( Mix_ParseRoute( argv[3], "AUTO", & message->Value ) ) )
	{
		message->Operation = MIX_DEFAULT;

		return ( Mix_ChangeRoute( message ) );
	}

	if ( ( argc == 4 ) && ( ! strcasecmp( argv[2], "REOPEN" ) ) &&
		( Mix_ParseRoute( argv[3], NULL, & message->Value ) ) )
	{
		message->Operation = MIX_REOPEN;

		return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
	}

	if ( ( argc == 5 ) && ( ! strcasecmp( argv[2], "ATTACH" ) ) &&
		( Mix_ParseRoute( argv[3], NULL, & message->Value ) ) && ( strlen( argv[4] ) < AUDIO_ENDPOINT_ID_SIZE ) )
	{
		message->Operation = MIX_ATTACH;

		strcpy( message->Data.ID, argv[4] );

		return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
	}

	if ( ( argc == 4 ) && ( ! strcasecmp( argv[2], "LOSS" ) ) &&
		( ( ! strcasecmp( argv[3], "PAUSE" ) ) || ( ! strcasecmp( argv[3], "FALLBACK" ) ) ) )
	{
		message->Operation = MIX_LOSS_POLICY;
		message->Value = ! strcasecmp( argv[3], "PAUSE" );

		return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
	}

	if ( ( argc == 4 ) && ( ! strcasecmp( argv[2], "MASTER" ) ) &&
		( Mix_ParseNumber( argv[3], & message->Value, 0, 100 ) ) )
	{
		message->Operation = MIX_MASTER;

		return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
	}

	if ( ( ( argc == 5 ) || ( argc == 6 ) ) && ( Mix_ParseNumber( argv[3], & stream, 1, MIX_STREAMS ) ) )
	{
		message->Stream = stream - 1;

		if ( ( ! strcasecmp( argv[2], "TONE" ) ) && ( Mix_ParseNumber( argv[4], & seconds, 1, 60 ) ) )
		{
			message->Rate = message->Stream ? 44100 : 48000;

			if ( ( argc == 5 ) || ( Mix_ParseNumber( argv[5], & message->Rate, MIX_MIN_RATE, MIX_MAX_RATE ) ) )
			{
				return ( Mix_Tone( request, seconds ) );
			}
		}
		else if ( ( argc == 5 ) && ( ! strcasecmp( argv[2], "FILE" ) ) )
		{
			return ( Mix_Wav( request, argv[4] ) );
		}
		else if ( ( argc == 5 ) && ( ! strcasecmp( argv[2], "GAIN" ) ) &&
			( Mix_ParseNumber( argv[4], & message->Value, 0, 100 ) ) )
		{
			message->Operation = MIX_GAIN;

			return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
		}
		else if ( ( argc == 5 ) && ( ! strcasecmp( argv[2], "MUTE" ) ) &&
			( ( ! strcasecmp( argv[4], "ON" ) ) || ( ! strcasecmp( argv[4], "OFF" ) ) ) )
		{
			message->Operation = MIX_MUTE;
			message->Value = ! strcasecmp( argv[4], "ON" );

			return ( Mix_Control( message ) ? RETURN_OK : RETURN_FAIL );
		}

		else if ( ( argc == 5 ) && ( ! strcasecmp( argv[2], "ROUTE" ) ) &&
			( Mix_ParseRoute( argv[4], "DEFAULT", & message->Value ) ) )
		{
			message->Operation = MIX_ROUTE;

			return ( Mix_ChangeRoute( message ) );
		}
	}

	Printf( "Usage: USB2Audio MIX SERVER [AUTO | output A ID [output B ID [output C ID [output D ID]]]]\n" );
	Printf( "       USB2Audio MIX TONE <1-8> <seconds 1-60> [rate]\n" );
	Printf( "       USB2Audio MIX FILE <1-8> <PCM16 WAV file>\n" );
	Printf( "       USB2Audio MIX GAIN <1-8> <percent 0-100>\n" );
	Printf( "       USB2Audio MIX ROUTE <1-8> <A|B|C|D|DEFAULT>\n" );
	Printf( "       USB2Audio MIX MUTE <1-8> <ON|OFF>\n" );
	Printf( "       USB2Audio MIX MASTER <percent 0-100>\n" );
	Printf( "       USB2Audio MIX DEFAULT <A|B|C|D|AUTO>\n" );
	Printf( "       USB2Audio MIX LOSS <PAUSE|FALLBACK>\n" );
	Printf( "       USB2Audio MIX ATTACH <A|B|C|D> <output ID>\n" );
	Printf( "       USB2Audio MIX REOPEN <A|B|C|D>\n" );
	Printf( "       USB2Audio MIX STATUS|SAVE|PREFS|SHUTDOWN\n" );
	Printf( "       USB2Audio MIX TEST [A|B|C|D|DEFAULT]\n" );
	Printf( "       USB2Audio MIX CHECKOUTPUT <output ID>\n" );

	return ( RETURN_FAIL );
}

// --

S32
Audio_TestMix( int argc, char **argv )
{
	struct MixExtendedMessage *request;
	struct MsgPort *port;
	struct AudioMixerStart options;

	U32 index;
	U32 previous;
	S32 result;

	if ( ( argc == 4 ) && ( ! strcasecmp( argv[2], "CHECKOUTPUT" ) ) )
	{
		return ( Mix_CheckOutput( argv[3] ) );
	}

	if ( ( argc >= 3 ) && ( argc <= 3 + (S32) MIX_OUTPUTS ) && ( ! strcasecmp( argv[2], "SERVER" ) ) )
	{
		options = (struct AudioMixerStart) { 0 };

		if ( ( argc > 3 ) && ( ( argc != 4 ) || ( strcasecmp( argv[3], "AUTO" ) ) ) )
		{
			options.OutputCount = argc - 3;

			for ( index = 0; index < options.OutputCount; index++ )
			{
				if ( ( ! argv[index + 3][0] ) || ( strlen( argv[index + 3] ) >= AUDIO_ENDPOINT_ID_SIZE ) )
				{
					Printf( "Specify distinct output IDs from USB2Audio LIST.\n" );

					return ( RETURN_FAIL );
				}

				for ( previous = 0; previous < index; previous++ )
				{
					if ( ! strcmp( options.OutputID[previous], argv[index + 3] ) )
					{
						Printf( "Specify distinct output IDs from USB2Audio LIST.\n" );

						return ( RETURN_FAIL );
					}
				}

				strcpy( options.OutputID[index], argv[index + 3] );
			}
		}

		if ( ! Mix_EnsureService( argc == 3 ? NULL : &options ) )
		{
			Printf( "Could not start the playback mixer with the requested settings.\n" );

			return ( RETURN_FAIL );
		}

		return ( RETURN_OK );
	}

	request = AllocVecTags( sizeof( *request ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	if ( ! request )
	{
		return ( RETURN_FAIL );
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	result = RETURN_FAIL;

	if ( port )
	{
		request->Message.Message.mn_ReplyPort = port;
		request->Message.Message.mn_Length = sizeof( request->Message );

		result = Mix_Command( request, argc, argv );

		FreeSysObject( ASOT_PORT, port );
	}

	FreeVec( request );

	return ( result );
}
