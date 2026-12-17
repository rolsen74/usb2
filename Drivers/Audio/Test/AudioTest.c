/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include <proto/dos.h>
#include <devices/ahi.h>
#include <devices/timer.h>
#include <devices/usb2.h>
#include <exec/execbase.h>
#include <interfaces/ahi.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <workbench/startup.h>
#include "../Common/AudioDevice.h"
#include "../Common/Wav.h"
#include "WavFile.h"
#include "EndpointList.h"

// --

S32 Audio_TestHDCP( const char *path );
S32 Audio_TestMix( int argc, char **argv );

// --

static const char *
SoundProgram( int argc, char **argv )
{
	const struct WBStartup *startup;

	const char *name;

	if ( argc > 0 )
	{
		name = argv[0];
	}
	else
	{
		startup = ( argc == 0 ) ? (const struct WBStartup *) argv : NULL;
		name = ( ( startup ) && ( startup->sm_NumArgs > 0 ) ) ? startup->sm_ArgList[0].wa_Name : NULL;
	}

	return ( name ? FilePart( name ) : "" );
}

// --

static S32
RunMixer( int argc, char **argv )
{
	char *arguments[7];

	int index;

	arguments[0] = "USB2Mixer";
	arguments[1] = "MIX";
	arguments[2] = "VOLUME";

	if ( argc <= 1 )
	{
		return ( Audio_TestMix( 3, arguments ) );
	}

	if ( argc >= (int) ( sizeof( arguments ) / sizeof( arguments[0] ) ) )
	{
		return ( RETURN_ERROR );
	}

	for( index = 1; index < argc; index++ )
	{
		arguments[index + 1] = argv[index];
	}

	return ( Audio_TestMix( argc + 1, arguments ) );
}

// --

static void
Audio_CheckFile( const char *name )
{
	BPTR lock;
	char path[512];

	lock = Lock( name, ACCESS_READ );

	if ( ! lock )
	{
		Printf( "%s could not be found or opened (DOS error %ld).\n", name, IoErr() );

		return;
	}

	if ( NameFromLock( lock, path, sizeof( path ) ) )
	{
		Printf( "%s resolves to %s\n", name, path );
	}
	else
	{
		Printf( "%s is present.\n", name );
	}

	UnLock( lock );
}

// --

static void
Audio_CheckSetup( void )
{
	const char *name;
	struct ExecBase *base;
	struct Library *driver;
	struct Node *device;

	char label[96];
	U32 size;
	S32 loaded;
	S32 registered;

	Audio_CheckFile( "LIBS:USB2/cls_Audio.Class" );

	Audio_CheckFile( "LIBS:USB2/cls_Audio.Driver" );

	base = (PTR) IExec->Data.LibBase;
	size = 0;

	Forbid();

	driver = (PTR) FindName( & base->LibList, "cls_Audio.Driver" );

	device = FindName( & base->DeviceList, AUDIO_DEVICE_NAME );

	loaded = driver != NULL;
	registered = device != NULL;

	if ( ( driver ) && ( driver->lib_IdString ) )
	{
		name = driver->lib_IdString;

		while ( ( size < sizeof( label ) - 1 ) && ( name[size] ) &&
			( name[size] != '\r' ) && ( name[size] != '\n' ) )
		{
			label[size] = name[size];
			size++;
		}
	}

	label[size] = 0;

	Permit();

	Printf( "Loaded cls_Audio.Driver: %s\n", size ? label : ( loaded ? "no version string" : "none" ) );

	Printf( "%s registered: %s\n", AUDIO_DEVICE_NAME, registered ? "yes" : "no" );
}

// --

static S32
Audio_TransferRequests( struct IOStdReq *ioreq, struct IOStdReq *other, U32 seconds )
{
	struct MsgPort *port;
	struct TimeRequest *timer;

	U32 mask;
	U32 signals;
	S32 result;

	result = FALSE;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		Printf( "Could not allocate timer port.\n" );

		return ( FALSE );
	}

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ),
		ASOIOR_ReplyPort, port, TAG_END );

	if ( ! timer )
	{
		Printf( "Could not allocate timer request.\n" );
		goto free_port;
	}

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, & timer->Request, 0 ) )
	{
		Printf( "Could not open timer.device.\n" );
		goto free_timer;
	}

	timer->Request.io_Command = TR_ADDREQUEST;
	timer->Time.Seconds = seconds;
	timer->Time.Microseconds = 0;
	mask = ( 1UL << port->mp_SigBit ) |
		( 1UL << ioreq->io_Message.mn_ReplyPort->mp_SigBit ) | SIGBREAKF_CTRL_C;
	signals = 0;

	SendIO( & timer->Request );

	SendIO( (PTR) ioreq );

	if ( other )
	{
		mask |= 1UL << other->io_Message.mn_ReplyPort->mp_SigBit;

		SendIO( (PTR) other );
	}

	while ( ( ( ! CheckIO( (PTR) ioreq ) ) || ( ( other ) && ( ! CheckIO( (PTR) other ) ) ) ) &&
		( ! CheckIO( & timer->Request ) ) &&
		( ! ( signals & SIGBREAKF_CTRL_C ) ) )
	{
		signals = Wait( mask );
	}

	if ( signals & SIGBREAKF_CTRL_C )
	{
		Printf( "Audio transfer interrupted.\n" );
	}
	else if ( ( ! CheckIO( (PTR) ioreq ) ) || ( ( other ) && ( ! CheckIO( (PTR) other ) ) ) )
	{
		Printf( "Audio transfer timed out.\n" );
	}
	else
	{
		result = TRUE;
	}

	if ( ! CheckIO( (PTR) ioreq ) )
	{
		AbortIO( (PTR) ioreq );
	}

	WaitIO( (PTR) ioreq );

	if ( other )
	{
		if ( ! CheckIO( (PTR) other ) )
		{
			AbortIO( (PTR) other );
		}

		WaitIO( (PTR) other );
	}

	if ( ! CheckIO( & timer->Request ) )
	{
		AbortIO( & timer->Request );
	}

	WaitIO( & timer->Request );

	CloseDevice( & timer->Request );

free_timer:
	FreeSysObject( ASOT_IOREQUEST, timer );

free_port:
	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --

static S32
Audio_Transfer( struct IOStdReq *ioreq, U32 seconds )
{
	return ( Audio_TransferRequests( ioreq, NULL, seconds ) );
}

// --

static U32
Audio_Peak( const U8 *samples, U32 length, U32 encoding, U32 bytes )
{
	U32 index;
	U32 peak;
	S32 sample;

	peak = 0;

	for( index = 0; index < length; index += bytes )
	{
		sample = AudioPCM_Decode( samples + index, encoding, bytes ) >> 16;

		if ( sample < 0 )
		{
			sample = -sample;
		}

		peak = MAX( peak, (U32) sample );
	}

	return ( peak );
}

// --

static S32
Audio_PlaySamples( struct IOStdReq *ioreq, const struct AudioFormat *format, U8 *samples, U32 frames )
{
	U32 bytes;
	U32 seconds;

	bytes = frames * AudioPCM_FrameBytes( format );
	seconds = 10 + 2 * ( frames / format->SampleRate );
	ioreq->io_Data = samples;
	ioreq->io_Length = bytes;
	ioreq->io_Command = CMD_WRITE;

	if ( ! Audio_Transfer( ioreq, seconds ) )
	{
		return ( RETURN_FAIL );
	}

	if ( ( ioreq->io_Error ) || ( ioreq->io_Actual != bytes ) )
	{
		Printf( "Playback failed: %ld, %lu of %lu bytes sent.\n",
			(S32) ioreq->io_Error, ioreq->io_Actual, bytes );

		if ( ioreq->io_Error == USB2Err_Host_NoBandWidth )
		{
			Printf( "The USB controller could not schedule audio. Stop any other USB capture and retry.\n" );
		}
		else if ( ioreq->io_Error == USB2Err_Host_IllegalSpeed )
		{
			Printf( "The controller cannot schedule audio at this device's USB speed.\n" );

			Printf( "Check the controller and hub path in USB2Analyzer.\n" );
		}

		return ( RETURN_FAIL );
	}

	Printf( "Played %lu bytes.\n", ioreq->io_Actual );

	return ( RETURN_OK );
}

// --

static void
Audio_FillTone( U8 *samples, U32 frames, U32 rate, U32 channels, S32 native, U32 encoding )
{
	U8 *output;
	U32 frame;
	U32 channel;
	U32 phase;
	U32 bytes;
	S32 sample;
	S32 wireSample;

	phase = 0;
	output = samples;
	bytes = AudioPCM_SampleBytes( encoding );

	for( frame = 0; frame < frames; frame++ )
	{
		// Quiet 440 Hz triangle wave. Scale the ramp with the device sample rate.
		sample = ( (U64) phase * 8192 ) / rate;
		sample = ( sample < 4096 ? sample : 8192 - sample ) - 2048;

		wireSample = sample * 65536;

		if ( bytes >= 3 )
		{
			wireSample = ( (U64) phase << 29 ) / rate;
			wireSample = ( wireSample < ( 1L << 28 ) ? wireSample : ( 1L << 29 ) - wireSample ) - ( 1L << 27 );
		}

		phase = ( phase + 440 ) % rate;

		for( channel = 0; channel < channels; channel++ )
		{
			if ( native )
			{
				*(S16 *) output = sample;
			}
			else
			{
				AudioPCM_Encode( output, encoding, bytes, wireSample );
			}

			output += bytes;
		}
	}
}

// --

static S32
Audio_TestAHIGain( struct AHIIFace *interface, struct AHIAudioCtrl *audio, Fixed gain )
{
	Fixed actual;
	ULONG error;

	actual = -1;

	error = interface->AHI_ControlAudio( audio, AHIC_OutputVolume, gain, TAG_DONE );

	if ( ! error )
	{
		error = interface->AHI_ControlAudio( audio, AHIC_OutputVolume_Query, & actual, TAG_DONE );
	}

	Printf( "AHI output gain $%08lx, read back $%08lx (error %lu).\n", (ULONG) gain, (ULONG) actual, error );

	if ( ( error ) || ( actual != gain ) )
	{
		return ( FALSE );
	}

	interface->AHI_Play( audio, AHIP_BeginChannel, 0, AHIP_Freq, 44100,
		AHIP_Vol, 0x10000, AHIP_Pan, 0x8000, AHIP_Sound, 0, AHIP_EndChannel, 0, TAG_DONE );

	error = interface->AHI_ControlAudio( audio, AHIC_Play, TRUE, TAG_DONE );

	if ( error )
	{
		Printf( "Could not start AHI playback (error %lu).\n", error );

		return ( FALSE );
	}

	Printf( "%s.\n", gain ? "Playing a quiet tone" : "Playing the same tone muted" );

	Delay( TICKS_PER_SECOND );

	error = interface->AHI_ControlAudio( audio, AHIC_Play, FALSE, TAG_DONE );

	if ( error )
	{
		Printf( "Could not stop AHI playback (error %lu).\n", error );
	}

	return ( ! error );
}

// --

static S32
Audio_TestAHIVolume( const char *modeName )
{
	struct MsgPort *port;
	struct AHIRequest *request;
	struct AHIIFace *interface;
	struct AHIAudioCtrl *audio;
	struct AHISampleInfo sound;

	char name[96];
	Fixed minimum;
	Fixed maximum;
	ULONG mode;
	ULONG error;
	S32 result;

	minimum = -1;
	maximum = -1;
	mode = AHI_INVALID_ID;
	result = RETURN_FAIL;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( result );
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! request )
	{
		goto free_port;
	}

	request->ahir_Version = 6;

	error = OpenDevice( AHINAME, AHI_NO_UNIT, (PTR) request, 0 );

	if ( error )
	{
		Printf( "Could not open AHI 6 (error %ld).\n", (LONG) error );

		goto free_request;
	}

	interface = (PTR) GetInterface( (PTR) request->ahir_Std.io_Device, "main", 1, NULL );

	if ( ! interface )
	{
		Printf( "Could not obtain the AHI main interface.\n" );

		goto close_ahi;
	}

	while( ( mode = interface->AHI_NextAudioID( mode ) ) != AHI_INVALID_ID )
	{
		name[0] = 0;

		if ( ( interface->AHI_GetAudioAttrs( mode, NULL, AHIDB_BufferLen, sizeof( name ),
			AHIDB_Name, name, TAG_DONE ) ) && ( ! strcmp( name, modeName ) ) )
		{
			break;
		}
	}

	if ( mode == AHI_INVALID_ID )
	{
		Printf( "%s is missing from the AHI database.\n", modeName );

		goto drop_interface;
	}

	if ( ! interface->AHI_GetAudioAttrs( mode, NULL, AHIDB_MinOutputVolume, & minimum,
		AHIDB_MaxOutputVolume, & maximum, TAG_DONE ) )
	{
		Printf( "Could not query the USB2 mode's output volume range.\n" );

		goto drop_interface;
	}

	Printf( "%s ($%08lx), output gain range $%08lx to $%08lx.\n",
		modeName, mode, (ULONG) minimum, (ULONG) maximum );

	if ( ( minimum != 0 ) || ( maximum != 0x10000 ) )
	{
		Printf( "Expected mute to unity. Check the installed usb2.audio version.\n" );

		goto drop_interface;
	}

	audio = interface->AHI_AllocAudio( AHIA_AudioID, mode, AHIA_MixFreq, 44100,
		AHIA_Channels, 1, AHIA_Sounds, 1, TAG_DONE );

	if ( ! audio )
	{
		Printf( "Could not allocate the USB2 AHI output. Close other AHI clients and check the USB output.\n" );

		goto drop_interface;
	}

	sound.ahisi_Type = AHIST_M16S;
	sound.ahisi_Length = 44100;

	sound.ahisi_Address = AllocVecTags( sound.ahisi_Length * sizeof( S16 ), AVT_Type, MEMF_SHARED, TAG_END );

	if ( ! sound.ahisi_Address )
	{
		Printf( "Could not allocate the AHI test samples.\n" );

		goto free_audio;
	}

	Audio_FillTone( sound.ahisi_Address, sound.ahisi_Length, 44100, 1, TRUE, AUDIO_ENCODING_PCM_S16LE );

	error = interface->AHI_LoadSound( 0, AHIST_SAMPLE, & sound, audio );

	if ( error )
	{
		Printf( "Could not load the AHI test tone (error %lu).\n", error );
	}
	else if ( ( Audio_TestAHIGain( interface, audio, 0x4000 ) ) &&
		( Audio_TestAHIGain( interface, audio, 0 ) ) )
	{
		result = RETURN_OK;
	}

free_audio:
	interface->AHI_FreeAudio( audio );

	FreeVec( sound.ahisi_Address );

drop_interface:
	DropInterface( (PTR) interface );

close_ahi:
	CloseDevice( (PTR) request );

free_request:
	FreeSysObject( ASOT_IOREQUEST, request );

free_port:
	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --

static S32
Audio_TestAHICapture( BOOL duplex )
{
	struct MsgPort *port;
	struct AHIRequest *read;
	struct AHIRequest *write;
	struct IOStdReq *other;

	S16 *capture;
	U8 *tone;
	U32 rate;
	U32 bytes;
	U32 index;
	U32 peak;
	S32 sample;
	S32 error;
	S32 result;

	read = NULL;
	write = NULL;
	other = NULL;
	capture = NULL;
	tone = NULL;
	rate = 44100;
	bytes = rate * sizeof( *capture );
	result = RETURN_FAIL;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( RETURN_FAIL );
	}

	read = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *read ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! read )
	{
		goto finished;
	}

	read->ahir_Version = 4;

	error = OpenDevice( AHINAME, AHI_DEFAULT_UNIT, (PTR) read, 0 );

	if ( error )
	{
		Printf( "Could not open AHI Unit 0 (error %ld).\n", error );

		goto finished;
	}

	capture = AllocVecTags( bytes, TAG_END );

	if ( ! capture )
	{
		goto close_audio;
	}

	if ( duplex )
	{
		write = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *write ), ASOIOR_ReplyPort, port, TAG_END );

		tone = AllocVecTags( bytes, TAG_END );

		if ( ( ! write ) || ( ! tone ) )
		{
			goto close_audio;
		}

		Audio_FillTone( tone, rate, rate, 1, TRUE, AUDIO_ENCODING_PCM_S16LE );

		other = & write->ahir_Std;
		other->io_Device = read->ahir_Std.io_Device;
		other->io_Unit = read->ahir_Std.io_Unit;
		other->io_Command = CMD_WRITE;
		other->io_Data = tone;
		other->io_Length = bytes;
		write->ahir_Version = read->ahir_Version;
		write->ahir_Type = AHIST_M16S;
		write->ahir_Frequency = rate;
		write->ahir_Volume = 0x4000;
		write->ahir_Position = 0x8000;
	}

	read->ahir_Std.io_Command = CMD_READ;
	read->ahir_Std.io_Data = capture;
	read->ahir_Std.io_Length = bytes;
	read->ahir_Type = AHIST_M16S;
	read->ahir_Frequency = rate;

	Printf( "%s through AHI Unit 0 for one second.\n", duplex ? "Recording and playing a quiet tone" : "Recording" );

	if ( Audio_TransferRequests( & read->ahir_Std, other, 10 ) )
	{
		Printf( "AHI read: error %ld, %lu of %lu bytes.\n",
			(S32) read->ahir_Std.io_Error, read->ahir_Std.io_Actual, bytes );

		if ( other )
		{
			Printf( "AHI write: error %ld, %lu of %lu bytes.\n", (S32) other->io_Error, other->io_Actual, bytes );
		}

		if ( ( ! read->ahir_Std.io_Error ) && ( read->ahir_Std.io_Actual == bytes ) &&
			( ( ! other ) || ( ( ! other->io_Error ) && ( other->io_Actual == bytes ) ) ) )
		{
			peak = 0;

			for( index = 0; index < rate; index++ )
			{
				sample = capture[index];
				peak = MAX( peak, (U32) ( sample < 0 ? -sample : sample ) );
			}

			Printf( "AHI input peak %lu of 32768.\n", peak );

			result = RETURN_OK;
		}
	}

close_audio:
	CloseDevice( (PTR) read );

finished:
	FreeVec( tone );

	FreeVec( capture );

	if ( write )
	{
		FreeSysObject( ASOT_IOREQUEST, write );
	}

	if ( read )
	{
		FreeSysObject( ASOT_IOREQUEST, read );
	}

	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --

static S32
Audio_TestAHI( S32 stereo )
{
	struct MsgPort *port;
	struct AHIRequest *ahi;

	S16 *samples;
	U32 bytes;
	U32 channels;
	U32 frame;
	U32 rate;
	S32 error;
	S32 result;

	rate = 44100;
	channels = stereo ? 2 : 1;
	bytes = rate * channels * sizeof( *samples );
	result = RETURN_FAIL;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( result );
	}

	ahi = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *ahi ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! ahi )
	{
		goto free_port;
	}

	ahi->ahir_Version = 4;

	error = OpenDevice( AHINAME, AHI_DEFAULT_UNIT, (PTR) ahi, 0 );

	if ( error )
	{
		Printf( "Could not open ahi.device unit 0 (error %ld).\n", error );

		goto free_request;
	}

	samples = AllocVecTags( bytes, TAG_END );

	if ( ! samples )
	{
		goto close_ahi;
	}

	Audio_FillTone( (U8 *) samples, rate, rate, channels, TRUE, AUDIO_ENCODING_PCM_S16LE );

	if ( stereo )
	{
		for( frame = 0; frame < rate; frame++ )
		{
			U32 silentChannel;

			silentChannel = ( frame < rate / 2 ) ? 1 : 0;
			samples[2 * frame + silentChannel] = 0;
		}
	}

	ahi->ahir_Std.io_Command = CMD_WRITE;
	ahi->ahir_Std.io_Data = samples;
	ahi->ahir_Std.io_Length = bytes;
	ahi->ahir_Type = stereo ? AHIST_S16S : AHIST_M16S;
	ahi->ahir_Frequency = rate;
	ahi->ahir_Volume = 0x10000;
	ahi->ahir_Position = 0x8000;
	ahi->ahir_Link = NULL;

	Printf( "Playing a one-second 440 Hz %s tone through ahi.device unit 0.\n",
		stereo ? "left-then-right" : "mono" );

	if ( Audio_Transfer( &ahi->ahir_Std, 10 ) )
	{
		// AHI can rewrite io_Length in sample frames during playback.
		Printf( "AHI write finished (error %ld, %lu of %lu bytes).\n",
			(S32) ahi->ahir_Std.io_Error, ahi->ahir_Std.io_Actual, bytes );

		if ( ( ! ahi->ahir_Std.io_Error ) && ( ahi->ahir_Std.io_Actual == bytes ) )
		{
			result = RETURN_OK;
		}
	}

	FreeVec( samples );

close_ahi:
	CloseDevice( (PTR) ahi );

free_request:
	FreeSysObject( ASOT_IOREQUEST, ahi );

free_port:
	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --

static S32
Audio_PlayWav( struct IOStdReq *ioreq, const struct AudioFormat *format, const char *name )
{
	struct AudioWav wav;

	U64 frames;
	U8 *data;
	U8 *samples;
	S32 result;

	result = RETURN_FAIL;
	samples = NULL;

	data = Audio_TestLoadWav( name, & wav );

	if ( ! data )
	{
		return ( result );
	}

	frames = ( (U64) wav.Frames * format->SampleRate + wav.Rate / 2 ) / wav.Rate;
	frames = MAX( 1, frames );

	if ( frames * format->Channels * 2 > AUDIO_TEST_WAV_LIMIT )
	{
		Printf( "The WAV would exceed the 32 MiB playback buffer after conversion.\n" );
		goto free_data;
	}

	if ( ( wav.Rate != format->SampleRate ) || ( wav.Channels != format->Channels ) )
	{
		samples = AllocVecTags( (U32) frames * format->Channels * 2, TAG_END );

		if ( ! samples )
		{
			Printf( "Could not allocate the converted PCM buffer.\n" );
			goto free_data;
		}

		Audio_Wav_Convert( & wav, samples, (U32) frames, format->SampleRate, format->Channels );
	}

	Printf( "Playing %s (%lu Hz, %lu channel(s))...\n", name, wav.Rate, wav.Channels );

	result = Audio_PlaySamples( ioreq, format, samples ? samples : wav.Samples, (U32) frames );

	FreeVec( samples );

free_data:
	FreeVec( data );

	return ( result );
}

// --

static S32
Audio_List( struct IOStdReq *ioreq )
{
	struct AudioEndpoint *entries;
	struct AudioEndpoint *entry;

	U32 index;
	U32 count;
	U32 rate;
	S32 result;
	S32 error;

	entries = AllocVecTags( AUDIO_ENDPOINT_CAPACITY * sizeof( *entries ), TAG_END );

	if ( ! entries )
	{
		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	error = Audio_TestQueryEndpoints( ioreq, entries, AUDIO_ENDPOINT_CAPACITY, & count, NULL );

	if ( error )
	{
		Printf( "Audio endpoint query failed: %ld\n", error );
	}
	else
	{
		if ( ! count )
		{
			Printf( "No audio endpoints attached.\n" );
		}

		for( index = 0; index < count; index++ )
		{
			entry = & entries[index];

			Printf( "%s  %s  %lu channel(s), %lu-bit PCM in %lu bytes, encoding %lu  %s\n",
				entry->Direction == AUDIO_ENDPOINT_INPUT ? "Input " : "Output",
				entry->Name, entry->DefaultFormat.Channels, entry->DefaultFormat.BitsPerSample,
				AudioPCM_SampleBytes( entry->DefaultFormat.Encoding ), entry->DefaultFormat.Encoding,
				entry->Flags & AUDIO_ENDPOINT_BUSY ? "busy" : "available" );

			Printf( "  ID %s, unit %lu, rates", entry->ID[0] ? entry->ID : "(unavailable)", entry->LegacyUnit );

			if ( entry->RateCount )
			{
				for( rate = 0; rate < entry->RateCount; rate++ )
				{
					Printf( " %lu", entry->Rates[rate] );
				}
			}
			else
			{
				Printf( " %lu-%lu", entry->MinimumRate, entry->MaximumRate );
			}

			Printf( " Hz\n" );
		}

		result = RETURN_OK;
	}

	FreeVec( entries );

	return ( result );
}

// --

static U32
Audio_ParseEncoding( const char *name )
{
	static const char * const names[] = { "S16", "S8", "U8", "S24", "S24_32", "S32" };

	U32 index;

	for( index = 0; index < sizeof( names ) / sizeof( names[0] ); index++ )
	{
		if ( ! strcasecmp( name, names[index] ) )
		{
			return ( index + 1 );
		}
	}

	return ( 0 );
}

// --

static S32
Audio_TestClock( struct IOStdReq *ioreq, S32 frequency )
{
	U32 value;
	S32 error;
	const char *label;

	label = frequency ? "frequency" : "validity";
	value = 0;
	ioreq->io_Command = frequency ? AUDIO_CMD_GET_CLOCK_RATE : AUDIO_CMD_GET_CLOCK_VALIDITY;
	ioreq->io_Data = &value;
	ioreq->io_Length = sizeof( value );

	error = DoIO( (PTR) ioreq );

	if ( error == IOERR_NOCMD )
	{
		Printf( "Clock %s is unavailable on this stream or audio driver.\n", label );

		return ( RETURN_WARN );
	}

	if ( ( error ) || ( ioreq->io_Actual != sizeof( value ) ) || ( ( ! frequency ) && ( value > 1 ) ) )
	{
		Printf( "Clock %s query failed (error %ld).\n", label, error );

		return ( RETURN_FAIL );
	}

	if ( frequency )
	{
		Printf( "USB audio clock frequency %lu Hz.\n", value );
	}
	else
	{
		Printf( "USB audio clock is %s.\n", value ? "valid" : "invalid" );
	}

	return ( RETURN_OK );
}

// --

static S32
Audio_TestChannelControl( struct IOStdReq *ioreq, U32 channel, S32 gain, S32 automatic, S32 input_gain, const char *state )
{
	const char *name;
	S32 minimum;
	S32 error;
	S32 volume;
	U8 muted;

	name = automatic ? "automatic gain" : input_gain ? "input gain" : gain ? "volume" : "mute";
	minimum = input_gain ? -32767 : AUDIO_GAIN_SILENCE;

	if ( state )
	{
		if ( gain )
		{
			char *end;

			volume = AUDIO_GAIN_SILENCE;

			if ( ( input_gain ) || ( strcasecmp( state, "SILENCE" ) ) )
			{
				volume = strtol( state, &end, 10 );

				if ( ( state == end ) || ( *end ) || ( volume < minimum ) || ( volume > 32767 ) )
				{
					Printf( input_gain ? "Use a signed integer from -32767 to 32767 in units of 1/256 dB.\n" :
						"Use SILENCE or a signed integer in units of 1/256 dB.\n" );

					return ( RETURN_FAIL );
				}
			}
		}
		else
		{
			if ( ( strcasecmp( state, "ON" ) ) && ( strcasecmp( state, "OFF" ) ) )
			{
				Printf( "Hardware %s expects ON or OFF.\n", name );

				return ( RETURN_FAIL );
			}

			muted = ! strcasecmp( state, "ON" );
		}
	}

	if ( input_gain )
	{
		ioreq->io_Command = state ? AUDIO_CMD_SET_INPUT_GAIN : AUDIO_CMD_GET_INPUT_GAIN;
	}
	else if ( gain )
	{
		ioreq->io_Command = state ? AUDIO_CMD_SET_CHANNEL_GAIN : AUDIO_CMD_GET_CHANNEL_GAIN;
	}
	else if ( automatic )
	{
		ioreq->io_Command = state ? AUDIO_CMD_SET_AUTOMATIC_GAIN : AUDIO_CMD_GET_AUTOMATIC_GAIN;
	}
	else
	{
		ioreq->io_Command = state ? AUDIO_CMD_SET_CHANNEL_MUTE : AUDIO_CMD_GET_CHANNEL_MUTE;
	}

	ioreq->io_Offset = channel;
	ioreq->io_Data = gain ? (PTR) &volume : (PTR) &muted;
	ioreq->io_Length = gain ? sizeof( volume ) : sizeof( muted );

	error = DoIO( (PTR) ioreq );

	if ( error == IOERR_NOCMD )
	{
		Printf( "USB hardware %s operation is unavailable on channel %lu.\n", name, channel );

		return ( RETURN_WARN );
	}

	if ( error == IOERR_BADADDRESS )
	{
		Printf( "The channel or requested hardware value is out of range.\n" );

		return ( RETURN_WARN );
	}

	if ( ( error ) || ( ioreq->io_Actual != ioreq->io_Length ) || ( ( ! gain ) && ( muted > 1 ) ) )
	{
		Printf( "Hardware %s operation on channel %lu failed (error %ld).\n", name, channel, error );

		return ( RETURN_FAIL );
	}

	if ( ! gain )
	{
		Printf( "USB audio hardware %s on channel %lu is %s.\n", name, channel, muted ? "on" : "off" );
	}
	else if ( volume == AUDIO_GAIN_SILENCE )
	{
		Printf( "USB audio hardware volume on channel %lu is silence.\n", channel );
	}
	else
	{
		Printf( "USB audio hardware %s on channel %lu is %ld in units of 1/256 dB.\n", name, channel, volume );
	}

	return ( RETURN_OK );
}

// --

static S32
Audio_TestMute( struct IOStdReq *ioreq, const char *state )
{
	struct AudioMute mute;

	S32 error;
	U8 value;

	if ( state )
	{
		value = ! strcasecmp( state, "ON" );
		ioreq->io_Command = AUDIO_CMD_SET_MUTE;
		ioreq->io_Data = &value;
		ioreq->io_Length = sizeof( value );

		error = DoIO( (PTR) ioreq );

		if ( error == IOERR_NOCMD )
		{
			Printf( "Writable hardware mute is unavailable on this endpoint.\n" );

			return ( RETURN_WARN );
		}

		if ( ( error ) || ( ioreq->io_Actual != sizeof( value ) ) )
		{
			Printf( "Hardware mute change could not be confirmed (error %ld).\n", error );

			return ( RETURN_FAIL );
		}
	}

	ioreq->io_Command = AUDIO_CMD_GET_MUTE;
	ioreq->io_Data = &mute;
	ioreq->io_Length = sizeof( mute );

	error = DoIO( (PTR) ioreq );

	if ( ( ! state ) && ( error == IOERR_NOCMD ) )
	{
		Printf( "Hardware mute is unavailable on this endpoint.\n" );

		return ( RETURN_WARN );
	}

	if ( ( error ) || ( ioreq->io_Actual != sizeof( mute ) ) || ( mute.Muted > 1 ) || ( mute.Writable > 1 ) )
	{
		Printf( "Hardware mute readback failed (error %ld).\n", error );

		return ( RETURN_FAIL );
	}

	if ( ( state ) && ( mute.Muted != value ) )
	{
		Printf( "Hardware mute change did not match readback.\n" );

		return ( RETURN_FAIL );
	}

	Printf( "USB audio hardware mute is %s%s.\n", mute.Muted ? "on" : "off", mute.Writable ? "" : " (read-only)" );

	return ( RETURN_OK );
}

// --

static S32
Audio_TestGainRanges( struct IOStdReq *ioreq, U32 channel, S32 input_gain )
{
	struct AudioGainRanges gain;
	const struct AudioGainSubrange *range;

	const char *name;
	U32 size;
	U32 index;
	S32 error;

	name = input_gain ? "input gain" : "volume";
	ioreq->io_Command = input_gain ? AUDIO_CMD_GET_INPUT_GAIN_RANGES :
		channel ? AUDIO_CMD_GET_CHANNEL_GAIN_RANGES : AUDIO_CMD_GET_GAIN_RANGES;
	ioreq->io_Offset = channel;
	ioreq->io_Data = &gain;
	ioreq->io_Length = sizeof( gain );

	error = DoIO( (PTR) ioreq );

	if ( error == IOERR_NOCMD )
	{
		Printf( "USB hardware %s ranges are unavailable on this endpoint.\n", name );

		return ( RETURN_WARN );
	}

	size = offsetof( struct AudioGainRanges, Ranges );

	if ( ( error ) || ( ioreq->io_Actual < size ) || ( ! gain.Count ) || ( gain.Count > AUDIO_GAIN_MAX_RANGES ) ||
		( ioreq->io_Actual != size + gain.Count * sizeof( *range ) ) )
	{
		Printf( "Hardware %s query failed (error %ld).\n", name, error );

		return ( RETURN_FAIL );
	}

	if ( gain.Current == AUDIO_GAIN_SILENCE )
	{
		Printf( "Current hardware gain is silence.\n" );
	}
	else
	{
		Printf( "Current hardware %s is %ld in units of 1/256 dB.\n", name, gain.Current );
	}

	for ( index = 0; index < gain.Count; index++ )
	{
		range = &gain.Ranges[index];

		if ( ( range->Minimum == AUDIO_GAIN_SILENCE ) && ( range->Maximum == AUDIO_GAIN_SILENCE ) )
		{
			Printf( "Range %lu: silence.\n", index + 1 );
		}
		else
		{
			Printf( "Range %lu: %ld to %ld, step %ld in units of 1/256 dB.\n",
				index + 1, range->Minimum, range->Maximum, range->Step );
		}
	}

	return ( RETURN_OK );
}

// --

int
main( int argc, char **argv )
{
struct MsgPort *port;
struct AudioEndpointRequest *request;
struct IOStdReq *ioreq;
struct AudioFormat format;

U8 header[AUDIO_WAV_MAX_HEADER_SIZE];
U8 *samples;
const char *endpoint;
const char *wav;
const char *mute_state;
const char *channel_state;
U32 unit;
U32 length;
U32 headerBytes;
U32 openFlags;
U32 control_channel;
U32 encoding;
U32 bytes;
U32 peak;
U32 index;
U8 padding;
BPTR file;
S32 result;
S32 playback;
S32 check;
S32 list;
S32 clock;
S32 mute;
S32 gain_ranges;
S32 channel_gain;
S32 automatic_gain;
S32 input_gain;
S32 error;
const char *program;

	program = SoundProgram( argc, argv );

	if ( ! strcasecmp( program, "USB2Mixer" ) )
	{
		return ( RunMixer( argc, argv ) );
	}

	result = RETURN_FAIL;
	endpoint = NULL;
	wav = NULL;
	mute_state = NULL;
	channel_state = NULL;
	playback = FALSE;
	check = FALSE;
	list = FALSE;
	clock = FALSE;
	mute = FALSE;
	control_channel = 0;
	channel_gain = FALSE;
	automatic_gain = FALSE;
	input_gain = FALSE;
	gain_ranges = FALSE;
	openFlags = 0;
	encoding = 0;
	padding = 0;

	if ( ( argc > 1 ) && ( ! strcasecmp( argv[1], "MIX" ) ) )
	{
		return ( Audio_TestMix( argc, argv ) );
	}

	if ( ( ( argc == 2 ) || ( argc == 3 ) ) && ( ! strcasecmp( argv[1], "HDCP" ) ) )
	{
		return ( Audio_TestHDCP( argc == 3 ? argv[2] : NULL ) );
	}

	if ( ( argc == 4 ) && ( ( ! strcasecmp( argv[1], "CLOCK" ) ) || ( ! strcasecmp( argv[1], "CLOCKRATE" ) ) ) &&
		( ( ! strcasecmp( argv[2], "INPUT" ) ) || ( ! strcasecmp( argv[2], "OUTPUT" ) ) ) )
	{
		clock = ! strcasecmp( argv[1], "CLOCKRATE" ) ? 2 : 1;
		playback = ! strcasecmp( argv[2], "OUTPUT" );
		endpoint = argv[3];
		openFlags = AUDIO_OPEN_NATIVE_PCM;
	}
	else if ( ( argc == 4 ) && ( ! strcasecmp( argv[1], "GAINRANGES" ) ) &&
		( ( ! strcasecmp( argv[2], "INPUT" ) ) || ( ! strcasecmp( argv[2], "OUTPUT" ) ) ) )
	{
		gain_ranges = TRUE;
		playback = ! strcasecmp( argv[2], "OUTPUT" );
		endpoint = argv[3];
		openFlags = AUDIO_OPEN_NATIVE_PCM;
	}
	else if ( ( ( ( ( argc == 5 ) || ( argc == 6 ) ) &&
		( ( ! strcasecmp( argv[1], "CHANNELMUTE" ) ) || ( ! strcasecmp( argv[1], "CHANNELGAIN" ) ) ||
			( ! strcasecmp( argv[1], "AGC" ) ) || ( ! strcasecmp( argv[1], "INPUTGAIN" ) ) ) ) ||
		( ( argc == 5 ) && ( ( ! strcasecmp( argv[1], "CHANNELGAINRANGES" ) ) ||
			( ! strcasecmp( argv[1], "INPUTGAINRANGES" ) ) ) ) ) &&
		( ( ! strcasecmp( argv[2], "INPUT" ) ) || ( ! strcasecmp( argv[2], "OUTPUT" ) ) ) )
	{
		char *end;
		unsigned long channel;
		S32 capture_control;

		automatic_gain = ! strcasecmp( argv[1], "AGC" );
		input_gain = ( ! strcasecmp( argv[1], "INPUTGAIN" ) ) || ( ! strcasecmp( argv[1], "INPUTGAINRANGES" ) );
		capture_control = ( automatic_gain ) || ( input_gain );

		if ( ( capture_control ) && ( strcasecmp( argv[2], "INPUT" ) ) )
		{
			Printf( "Use %s with an input endpoint.\n", argv[1] );

			return ( result );
		}

		channel = strtoul( argv[4], &end, 10 );

		if ( ( ( ! capture_control ) && ( ! channel ) ) || ( channel > 2 ) || ( argv[4] == end ) || ( *end ) ||
			( argv[4][strspn( argv[4], "0123456789" )] ) )
		{
			Printf( capture_control ? "Choose master 0 or PCM channel 1 or 2.\n" : "Choose a PCM channel from 1 to 2.\n" );

			return ( result );
		}

		control_channel = channel;
		channel_gain = ( input_gain ) || ( ! strcasecmp( argv[1], "CHANNELGAIN" ) );
		gain_ranges = ( ! strcasecmp( argv[1], "CHANNELGAINRANGES" ) ) || ( ! strcasecmp( argv[1], "INPUTGAINRANGES" ) );
		channel_state = argc == 6 ? argv[5] : NULL;
		playback = ! strcasecmp( argv[2], "OUTPUT" );
		endpoint = argv[3];
		openFlags = AUDIO_OPEN_NATIVE_PCM;
	}
	else if ( ( ( argc == 4 ) || ( argc == 5 ) ) && ( ! strcasecmp( argv[1], "MUTE" ) ) &&
		( ( ! strcasecmp( argv[2], "INPUT" ) ) || ( ! strcasecmp( argv[2], "OUTPUT" ) ) ) )
	{
		if ( ( argc == 5 ) && ( strcasecmp( argv[4], "ON" ) ) && ( strcasecmp( argv[4], "OFF" ) ) )
		{
			Printf( "Hardware mute expects ON or OFF.\n" );

			return ( result );
		}

		mute = TRUE;
		playback = ! strcasecmp( argv[2], "OUTPUT" );
		endpoint = argv[3];
		mute_state = argc == 5 ? argv[4] : NULL;
		openFlags = AUDIO_OPEN_NATIVE_PCM;
	}
	else if ( ( ( argc == 4 ) || ( argc == 5 ) ) && ( ! strcasecmp( argv[1], "NATIVE" ) ) &&
		( ( ! strcasecmp( argv[2], "INPUT" ) ) || ( ! strcasecmp( argv[2], "OUTPUT" ) ) ) )
	{
		playback = ! strcasecmp( argv[2], "OUTPUT" );
		endpoint = argv[3];
		openFlags = AUDIO_OPEN_NATIVE_PCM;

		if ( argc == 5 )
		{
			encoding = Audio_ParseEncoding( argv[4] );

			if ( ! encoding )
			{
				Printf( "Choose S8, U8, S16, S24, S24_32, or S32.\n" );

				return ( result );
			}
		}
	}
	else if ( ( ( argc == 2 ) || ( argc == 3 ) ) && ( ! strcasecmp( argv[1], "PLAY" ) ) )
	{
		playback = TRUE;
		wav = ( argc == 3 ) ? argv[2] : NULL;
	}
	else if ( ( ( argc == 3 ) || ( argc == 4 ) ) && ( ! strcasecmp( argv[1], "OUTPUT" ) ) )
	{
		playback = TRUE;
		endpoint = argv[2];
		wav = ( argc == 4 ) ? argv[3] : NULL;
	}
	else if ( ( argc == 3 ) && ( ! strcasecmp( argv[1], "INPUT" ) ) )
	{
		endpoint = argv[2];
	}
	else if ( ( argc == 2 ) && ( ! strcasecmp( argv[1], "CHECK" ) ) )
	{
		check = TRUE;
	}
	else if ( ( argc == 2 ) && ( ! strcasecmp( argv[1], "LIST" ) ) )
	{
		list = TRUE;
	}
	else if ( ( argc == 3 ) && ( ! strcasecmp( argv[1], "AHI" ) ) && ( ! strcasecmp( argv[2], "RECORD" ) ) )
	{
		return ( Audio_TestAHICapture( FALSE ) );
	}
	else if ( ( argc == 3 ) && ( ! strcasecmp( argv[1], "AHI" ) ) && ( ! strcasecmp( argv[2], "DUPLEX" ) ) )
	{
		return ( Audio_TestAHICapture( TRUE ) );
	}
	else if ( ( ( argc == 3 ) || ( argc == 4 ) ) && ( ! strcasecmp( argv[1], "AHI" ) ) &&
		( ! strcasecmp( argv[2], "VOLUME" ) ) )
	{
		const char *bits;

		bits = argc == 4 ? argv[3] : "16";

		if ( ! strcmp( bits, "8" ) )
		{
			return ( Audio_TestAHIVolume( "USB2 :  8-bit stereo playback" ) );
		}

		if ( ! strcmp( bits, "16" ) )
		{
			return ( Audio_TestAHIVolume( "USB2 : 16-bit stereo playback" ) );
		}

		if ( ! strcmp( bits, "24" ) )
		{
			return ( Audio_TestAHIVolume( "USB2 : 24-bit HiFi stereo playback" ) );
		}

		if ( ! strcmp( bits, "32" ) )
		{
			return ( Audio_TestAHIVolume( "USB2 : 32-bit HiFi stereo playback" ) );
		}

		Printf( "Choose 8, 16, 24, or 32 for the AHI volume test.\n" );

		return ( result );
	}
	else if ( ( ( argc == 2 ) || ( ( argc == 3 ) && ( ! strcasecmp( argv[2], "STEREO" ) ) ) ) &&
		( ! strcasecmp( argv[1], "AHI" ) ) )
	{
		return ( Audio_TestAHI( argc == 3 ) );
	}
	else if ( argc > 1 )
	{
		Printf( "Usage: USB2Audio [LIST|PLAY [WAV file]|AHI [STEREO|VOLUME [8|16|24|32]|RECORD|DUPLEX]|CHECK|INPUT ID|OUTPUT ID [WAV file]]\n" );
		Printf( "       USB2Audio NATIVE INPUT|OUTPUT ID [S8|U8|S16|S24|S24_32|S32]\n" );
		Printf( "       USB2Audio CLOCK|CLOCKRATE INPUT|OUTPUT ID\n" );
		Printf( "       USB2Audio MUTE INPUT|OUTPUT ID [ON|OFF]\n" );
		Printf( "       USB2Audio CHANNELMUTE INPUT|OUTPUT ID CHANNEL [ON|OFF]\n" );
		Printf( "       USB2Audio CHANNELGAIN INPUT|OUTPUT ID CHANNEL [VALUE|SILENCE]\n" );
		Printf( "       USB2Audio GAINRANGES INPUT|OUTPUT ID\n" );
		Printf( "       USB2Audio HDCP [18-byte subheader file]\n" );
		Printf( "       USB2Audio MIX (show mixer test commands)\n" );
		Printf( "       USB2Audio CHANNELGAINRANGES INPUT|OUTPUT ID CHANNEL\n" );
		Printf( "       USB2Audio AGC INPUT ID CHANNEL [ON|OFF]\n" );
		Printf( "       USB2Audio INPUTGAIN INPUT ID CHANNEL [VALUE]\n" );
		Printf( "       USB2Audio INPUTGAINRANGES INPUT ID CHANNEL\n" );

		return ( result );
	}

	if ( ( endpoint ) && ( strlen( endpoint ) >= AUDIO_ENDPOINT_ID_SIZE ) )
	{
		Printf( "Audio endpoint ID is too long.\n" );

		return ( result );
	}

	if ( check )
	{
		Audio_CheckSetup();
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( result );
	}

	request = (PTR) AllocSysObjectTags( ASOT_IOREQUEST,
		ASOIOR_Size, sizeof( *request ),
		ASOIOR_ReplyPort, port,
		TAG_END );

	if ( ! request )
	{
		FreeSysObject( ASOT_PORT, port );

		return ( result );
	}

	ioreq = & request->IO;
	unit = playback ? AUDIO_PLAYBACK_UNIT_BASE : 0;

	if ( list )
	{
		unit = USB2_MEDIA_QUERY_UNIT;
	}
	else if ( endpoint )
	{
		unit = AUDIO_UNIT_ENDPOINT;
		request->Version = AUDIO_ENDPOINT_VERSION;
		request->Direction = playback ? AUDIO_ENDPOINT_OUTPUT : AUDIO_ENDPOINT_INPUT;

		strcpy( request->ID, endpoint );
	}

	error = OpenDevice( AUDIO_DEVICE_NAME, unit, (PTR) ioreq, openFlags );

	if ( error )
	{
		Printf( "Could not open %s (error %ld).\n", AUDIO_DEVICE_NAME, error );

		goto cleanup;
	}

	if ( list )
	{
		result = Audio_List( ioreq );

		goto close_device;
	}

	if ( clock )
	{
		result = Audio_TestClock( ioreq, clock == 2 );

		goto close_device;
	}

	if ( ( ! gain_ranges ) && ( ( control_channel ) || ( automatic_gain ) || ( input_gain ) ) )
	{
		result = Audio_TestChannelControl( ioreq, control_channel, channel_gain, automatic_gain, input_gain, channel_state );

		goto close_device;
	}

	if ( mute )
	{
		result = Audio_TestMute( ioreq, mute_state );

		goto close_device;
	}

	if ( gain_ranges )
	{
		result = Audio_TestGainRanges( ioreq, control_channel, input_gain );

		goto close_device;
	}

	if ( encoding )
	{
		ioreq->io_Command = AUDIO_CMD_SET_ENCODING;
		ioreq->io_Data = & encoding;
		ioreq->io_Length = sizeof( encoding );
		ioreq->io_Offset = 0;

		if ( DoIO( (PTR) ioreq ) )
		{
			Printf( "USB PCM encoding %lu could not be selected (error %ld).\n", encoding, (S32) ioreq->io_Error );

			goto close_device;
		}
	}

	ioreq->io_Command = AUDIO_CMD_QUERY;
	ioreq->io_Data = & format;
	ioreq->io_Length = sizeof( format );

	if ( DoIO( (PTR) ioreq ) )
	{
		Printf( "Audio format query failed: %ld\n", (S32) ioreq->io_Error );
		goto close_device;
	}

	bytes = AudioPCM_SampleBytes( format.Encoding );

	if ( ( ! bytes ) || ( format.BitsPerSample != AudioPCM_ValidBits( format.Encoding ) ) ||
		( ( ! openFlags ) && ( format.Encoding != AUDIO_ENCODING_PCM_S16LE ) ) ||
		( ! format.SampleRate ) || ( format.SampleRate > 0x00ffffff ) ||
		( ( format.Channels != 1 ) && ( format.Channels != 2 ) &&
			( ( playback ) || ( format.Channels != 4 ) ) ) )
	{
		Printf( "The device did not report a supported PCM format.\n" );
		goto close_device;
	}

	Printf( "Audio endpoint %04lx:%04lx, %ld Hz, %ld channel(s), %ld-bit PCM in %lu bytes, encoding %lu\n",
		format.VendorID, format.DeviceID, format.SampleRate,
		format.Channels, format.BitsPerSample, bytes, format.Encoding );

	if ( check )
	{
		result = RETURN_OK;
		goto close_device;
	}

	if ( wav )
	{
		result = Audio_PlayWav( ioreq, & format, wav );
		goto close_device;
	}

	length = format.SampleRate * AudioPCM_FrameBytes( & format );

	if ( length > AUDIO_TEST_WAV_LIMIT )
	{
		goto close_device;
	}

	samples = AllocVecTags( length, TAG_END );

	if ( ! samples )
	{
		Printf( "Could not allocate sample buffer.\n" );
		goto close_device;
	}

	if ( playback )
	{
		Audio_FillTone( samples, format.SampleRate, format.SampleRate, format.Channels, FALSE, format.Encoding );

		result = Audio_PlaySamples( ioreq, & format, samples, format.SampleRate );

		goto free_samples;
	}

	ioreq->io_Command = CMD_READ;
	ioreq->io_Data = samples;
	ioreq->io_Length = length;

	Printf( "Recording one second from the USB microphone...\n" );

	if ( ! Audio_Transfer( ioreq, 10 ) )
	{
		goto free_samples;
	}

	if ( ioreq->io_Error == AUDIO_ERR_SHORT_READ )
	{
		Printf( "Some USB audio intervals were lost. Saving the PCM received.\n" );
	}
	else if ( ioreq->io_Error )
	{
		Printf( "Capture failed: %ld, %ld bytes received\n",
			(S32) ioreq->io_Error, ioreq->io_Actual );

		if ( ioreq->io_Error == USB2Err_Host_NoBandWidth )
		{
			Printf( "The USB controller could not schedule the microphone. Close the video preview and retry.\n" );
		}
		else if ( ioreq->io_Error == AUDIO_ERR_NO_SAMPLES )
		{
			Printf( "The microphone returned no PCM samples in consecutive USB reads.\n" );
		}
		else if ( ioreq->io_Error == AUDIO_ERR_RATE_SETUP )
		{
			Printf( "The microphone did not accept the sample-rate setup request.\n" );
		}
		else if ( ioreq->io_Error == AUDIO_ERR_NO_PACKETS )
		{
			Printf( "Every isochronous packet failed in consecutive USB reads.\n" );
		}

		goto free_samples;
	}

	if ( ( ! ioreq->io_Actual ) || ( ioreq->io_Actual > length ) ||
		( ioreq->io_Actual % AudioPCM_FrameBytes( & format ) ) )
	{
		Printf( "Capture returned an invalid PCM length (%lu bytes).\n", ioreq->io_Actual );
		goto free_samples;
	}

	length = ioreq->io_Actual;

	peak = Audio_Peak( samples, length, format.Encoding, bytes );

	if ( format.Encoding == AUDIO_ENCODING_PCM_S8 )
	{
		for( index = 0; index < length; index++ )
		{
			samples[index] ^= 0x80;
		}
	}

	headerBytes = Audio_Wav_FormatHeader( header, length, format.SampleRate, format.Channels, format.BitsPerSample, bytes );

	file = Open( "RAM:usb2audio.wav", MODE_NEWFILE );

	if ( ! file )
	{
		Printf( "Could not create RAM:usb2audio.wav\n" );
		goto free_samples;
	}

	if ( ( Write( file, header, headerBytes ) == (S32) headerBytes ) &&
		( Write( file, samples, length ) == (S32) length ) &&
		( ( ! ( length & 1U ) ) || ( Write( file, & padding, 1 ) == 1 ) ) )
	{
		Printf( "Saved %ld bytes to RAM:usb2audio.wav, peak %lu/32768\n",
			length, peak );
		result = RETURN_OK;
	}
	else
	{
		Printf( "Could not write complete WAV file.\n" );
	}

	Close( file );

free_samples:
	FreeVec( samples );

close_device:
	CloseDevice( (PTR) ioreq );

cleanup:
	FreeSysObject( ASOT_IOREQUEST, ioreq );
	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --
