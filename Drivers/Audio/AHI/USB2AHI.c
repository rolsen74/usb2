
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include <interfaces/dos.h>
#include <interfaces/utility.h>
#include <interfaces/ahi_sub.h>
#include <dos/dostags.h>
#include <exec/exectags.h>
#include <exec/resident.h>
#include <devices/timer.h>
#include <devices/usb2.h>
#include "USB2AHI.h"
#include "USB2ModeTags.h"

// --

#define DRIVER_NAME "usb2.audio"
#define DRIVER_REVISION 18
#define DRIVER_ID DRIVER_NAME " 6.18 (28.11.2026)\r\n"
#define WORKER_NAME "USB2 AHI playback"
#define OUTPUT_NAME "USB audio"
#define OUTPUT_VOLUME_FULL USB2_AHI_GAIN_UNITY
#define OUTPUT_VOLUME_DEFAULT ( OUTPUT_VOLUME_FULL / 4 )
#define PLAYBACK_QUEUE_DEPTH 2
#define PLAYBACK_TIMEOUT_SECONDS 5
#define PLAYBACK_ZERO_WRITE_LIMIT 3
#define UNUSED __attribute__((unused))
#define USED __attribute__((used))

struct ExecIFace *IExec;

static const struct AHIRates PlaybackRates =
{
	9, { 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000 }
};

struct Playback
{
	struct IOStdReq *Request;
	struct MsgPort *CallerPort;
	struct SignalSemaphore Lifetime;
	struct Task *Worker;
	struct Task *Parent;
	struct Library *DOSBase;
	struct Library *UtilityBase;
	struct DOSIFace *DOS;
	struct UtilityIFace *Utility;
	struct AHIAudioCtrlDrv *Audio;
	struct AudioPlaybackInfo Output;
	struct AHIRates Rates;
	struct AHIRecording Record;
	struct AudioEndpoint *Inputs;
	ULONG InputCount;
	ULONG InputIndex;
	U64 BatchSamples;
	ULONG BatchBytes;
	ULONG WriteDepth;
	U8 *Mix;
	S32 *MixedPCM;
	U8 *PCM;
	ULONG StartMask;
	ULONG StartError;
	LONG Volume;
	LONG MixedVolume;
	BOOL OutputFailed;
	ULONG ModeBits;
	ULONG OutputUnit;
	enum AHIOutputSelection OutputSelection;
};

struct PlaybackSource
{
	ULONG Offset;
	ULONG Remaining;
	ULONG Position;
	LONG Current[2];
	LONG Next[2];
	struct AHIPlaybackFilter Filter;
	BOOL Ready;
};

struct PlaybackStats
{
	ULONG Written;
	ULONG GapUS;
	BOOL SignalFound;
};

static BOOL TryUSBPlayback( struct Playback *play, ULONG unit, ULONG rate, ULONG bits );
static BOOL TryAutomaticUSBPlayback( struct Playback *play, ULONG rate, ULONG bits );

// --

static ULONG
MixPlayback( struct Playback *play, S32 *pcm )
{
	struct AHIAudioCtrlDrv *audio;

	ULONG frames;
	ULONG index;
	ULONG step;
	ULONG sampleBytes;
	LONG volume;
	S64 left;
	S64 right;
	const S16 *standard;
	const S32 *wide;
	BOOL stereo;
	BOOL hifi;

	audio = play->Audio;

	Forbid();

	if ( audio->ahiac_PlayerFunc )
	{
		play->Utility->CallHookPkt( audio->ahiac_PlayerFunc, audio, NULL );
	}

	frames = audio->ahiac_BuffSamples;
	stereo = ( audio->ahiac_BuffType == AHIST_S16S ) || ( audio->ahiac_BuffType == AHIST_S32S );
	hifi = ( audio->ahiac_BuffType == AHIST_M32S ) || ( audio->ahiac_BuffType == AHIST_S32S );
	step = stereo ? 2 : 1;
	sampleBytes = hifi ? 4 : 2;

	if ( ( ! audio->ahiac_MixerFunc ) || ( ! frames ) ||
		( ( audio->ahiac_BuffType != AHIST_M16S ) && ( ! stereo ) && ( ! hifi ) ) ||
		( frames > audio->ahiac_MaxBuffSamples ) || ( frames > audio->ahiac_BuffSize / ( step * sampleBytes ) ) )
	{
		Permit();

		DebugPrintF( "USB2 AHI: unusable mix buffer type %lu, %lu frames (max %lu), %lu bytes.\n",
			audio->ahiac_BuffType, frames, audio->ahiac_MaxBuffSamples, audio->ahiac_BuffSize );

		return ( 0 );
	}

	play->Utility->CallHookPkt( audio->ahiac_MixerFunc, audio, play->Mix );

	Permit();

	volume = __atomic_load_n( & play->Volume, __ATOMIC_RELAXED );

	if ( volume != play->MixedVolume )
	{
		play->MixedVolume = volume;

		DebugPrintF( "USB2 AHI: mixer output gain $%08lx (unity $00010000).\n", (ULONG) volume );
	}

	standard = (APTR) play->Mix;
	wide = (APTR) play->Mix;

	for( index = 0; index < frames; index++ )
	{
		if ( hifi )
		{
			left = wide[0];
			right = stereo ? wide[1] : left;
			wide += step;
		}
		else
		{
			left = standard[0];
			right = stereo ? standard[1] : left;
			standard += step;
		}

		if ( play->Output.Format.Channels == 1 )
		{
			left = ( left + right ) / 2;
		}

		left = ( left * volume ) / OUTPUT_VOLUME_FULL;
		*pcm++ = hifi ? (S32) left : (S32) ( (U32) left << 16 );

		if ( play->Output.Format.Channels == 2 )
		{
			right = ( right * volume ) / OUTPUT_VOLUME_FULL;
			*pcm++ = hifi ? (S32) right : (S32) ( (U32) right << 16 );
		}
	}

	return ( frames * play->Output.Format.Channels );
}

// --

static ULONG
Playback_BatchBytes( struct Playback *play, ULONG *phase )
{
	U64 samples;

	// Match the backend's packet phase across whole USB batches.
	samples = play->BatchSamples + *phase;
	*phase = samples % 1000000U;

	return ( ( samples / 1000000U ) * AudioPCM_FrameBytes( & play->Output.Format ) );
}

// --

static BOOL
Playback_Refill( struct Playback *play, struct PlaybackSource *source )
{
	if ( ! source->Remaining )
	{
		if ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C )
		{
			return ( FALSE );
		}

		source->Offset = 0;

		source->Remaining = MixPlayback( play, play->MixedPCM );
	}

	return ( source->Remaining != 0 );
}

// --

static BOOL
Playback_ReadFrame( struct Playback *play, struct PlaybackSource *source, LONG *samples )
{
	ULONG channel;

	if ( ! Playback_Refill( play, source ) )
	{
		return ( FALSE );
	}

	for( channel = 0; channel < play->Output.Format.Channels; channel++ )
	{
		samples[channel] = play->MixedPCM[source->Offset++];
		source->Remaining--;
	}

	if ( source->Filter.Enabled )
	{
		AHI_FilterFrame( & source->Filter, samples, play->Output.Format.Channels );
	}

	return ( TRUE );
}

// --

static inline void
Playback_Encode( const struct Playback *play, U8 *dest, ULONG bytes, LONG sample )
{
	if ( ( play->ModeBits == 8 ) && ( bytes > 1 ) )
	{
		sample = (S32) ( (U32) sample & 0xff000000U );
	}

	AudioPCM_Encode( dest, play->Output.Format.Encoding, bytes, sample );
}

// --

static BOOL
Playback_Resample( struct Playback *play, struct PlaybackSource *source, U8 *dest, ULONG length )
{
	ULONG outputRate;
	ULONG mixRate;
	ULONG channel;
	ULONG bytes;
	LONG fraction;
	LONG sample;

	outputRate = play->Output.Format.SampleRate;
	mixRate = play->Audio->ahiac_MixFreq;
	bytes = AudioPCM_SampleBytes( play->Output.Format.Encoding );

	if ( ! source->Ready )
	{
		if ( ( ! Playback_ReadFrame( play, source, source->Current ) ) ||
			( ! Playback_ReadFrame( play, source, source->Next ) ) )
		{
			return ( FALSE );
		}

		source->Ready = TRUE;
	}

	while( length )
	{
		while( source->Position >= outputRate )
		{
			source->Current[0] = source->Next[0];

			if ( play->Output.Format.Channels == 2 )
			{
				source->Current[1] = source->Next[1];
			}

			if ( ! Playback_ReadFrame( play, source, source->Next ) )
			{
				return ( FALSE );
			}

			source->Position -= outputRate;
		}

		// Keep an exact frame position across USB writes and mixer buffers.
		fraction = ( (U64) source->Position << 15 ) / outputRate;

		for( channel = 0; channel < play->Output.Format.Channels; channel++ )
		{
			sample = source->Current[channel] +
				( ( (S64) source->Next[channel] - source->Current[channel] ) * fraction ) / 32768;

			Playback_Encode( play, dest, bytes, sample );

			dest += bytes;
			length -= bytes;
		}

		source->Position += mixRate;
	}

	return ( TRUE );
}

// --

static BOOL
Playback_Fill( struct Playback *play, struct PlaybackSource *source, U8 *dest, ULONG length )
{
	ULONG bytes;
	ULONG samples;
	ULONG index;

	if ( play->Audio->ahiac_MixFreq != play->Output.Format.SampleRate )
	{
		return ( Playback_Resample( play, source, dest, length ) );
	}

	bytes = AudioPCM_SampleBytes( play->Output.Format.Encoding );

	while( length )
	{
		if ( ! Playback_Refill( play, source ) )
		{
			return ( FALSE );
		}

		samples = MIN( length / bytes, source->Remaining );

		for( index = 0; index < samples; index++ )
		{
			Playback_Encode( play, dest, bytes, play->MixedPCM[source->Offset++] );

			dest += bytes;
		}

		source->Remaining -= samples;
		length -= samples * bytes;
	}

	return ( TRUE );
}

// --

void
AHI_DrainIO( struct IOStdReq *io )
{
	if ( ! CheckIO( (APTR) io ) )
	{
		AbortIO( (APTR) io );
	}

	WaitIO( (APTR) io );
}

// --

ULONG
AHI_WaitIO( struct IOStdReq *io, struct TimeRequest *timer, BOOL interruptible )
{
	ULONG signals;
	ULONG mask;
	ULONG stopMask;
	ULONG result;

	stopMask = interruptible ? SIGBREAKF_CTRL_C : 0;

	signals = SetSignal( 0, 0 );

	result = AHIE_OK;

	if ( signals & stopMask )
	{
		result = AHIE_ABORTED;
	}
	else if ( ! CheckIO( (APTR) io ) )
	{
		mask = ( 1UL << io->io_Message.mn_ReplyPort->mp_SigBit ) | stopMask;
		timer->Request.io_Command = TR_ADDREQUEST;
		timer->Time.Seconds = PLAYBACK_TIMEOUT_SECONDS;
		timer->Time.Microseconds = 0;

		SendIO( & timer->Request );

		while( ( ! ( signals & stopMask ) ) && ( ! CheckIO( (APTR) io ) ) &&
			( ! CheckIO( & timer->Request ) ) )
		{
			signals = Wait( mask );
		}

		if ( signals & stopMask )
		{
			result = AHIE_ABORTED;
		}
		else if ( ! CheckIO( (APTR) io ) )
		{
			result = AHIE_UNKNOWN;
		}

		AHI_DrainIO( (APTR) & timer->Request );
	}

	if ( result != AHIE_ABORTED )
	{
		AHI_DrainIO( io );
	}

	return ( result );
}

// --

static void
Playback_Account( struct Playback *play, struct IOStdReq *io, struct PlaybackStats *stats )
{
	ULONG actual;
	ULONG index;
	U8 silence;

	actual = MIN( io->io_Actual, io->io_Length );
	stats->Written += MIN( actual, ~0UL - stats->Written );
	silence = play->Output.Format.Encoding == AUDIO_ENCODING_PCM_U8 ? 0x80 : 0;

	if ( io->io_Command == AUDIO_CMD_QUEUE_WRITE )
	{
		stats->GapUS += MIN( io->io_Offset, ~0UL - stats->GapUS );
	}

	if ( ( ! stats->SignalFound ) && ( actual == io->io_Length ) )
	{
		for( index = 0; index < actual; index++ )
		{
			if ( ((U8 *) io->io_Data)[index] != silence )
			{
				stats->SignalFound = TRUE;

				break;
			}
		}
	}
}

// --

static ULONG
Playback_StartOutput( struct Playback *play, struct IOStdReq **requests, struct TimeRequest *timer,
	ULONG depth, ULONG *phase, struct PlaybackStats *stats )
{
	struct IOStdReq *io;

	ULONG slot;
	ULONG result;

	io = requests[0];
	io->io_Command = CMD_RESET;
	io->io_Data = NULL;
	io->io_Length = 0;

	SendIO( (APTR) io );

	result = AHI_WaitIO( io, timer, TRUE );

	if ( result == AHIE_ABORTED )
	{
		AHI_DrainIO( io );
	}

	if ( ( result != AHIE_OK ) || ( io->io_Error ) )
	{
		DebugPrintF( "USB2 AHI: could not reset USB playback (error %ld).\n", (LONG) io->io_Error );

		return ( ( result != AHIE_OK ) ? result : AHIE_UNKNOWN );
	}

	// Leave a silent write pending while the first live batch is mixed.
	for( slot = 0; slot < depth; slot++ )
	{
		io = requests[slot];
		io->io_Command = ( depth > 1 ) ? AUDIO_CMD_QUEUE_WRITE : CMD_WRITE;
		io->io_Data = play->PCM + slot * play->BatchBytes;
		io->io_Offset = 0;

		io->io_Length = Playback_BatchBytes( play, phase );

		SendIO( (APTR) io );
	}

	io = requests[0];
	result = AHI_WaitIO( io, timer, TRUE );

	if ( result == AHIE_ABORTED )
	{
		AHI_DrainIO( io );
	}

	Playback_Account( play, io, stats );

	if ( ( result != AHIE_OK ) || ( ! io->io_Actual ) ||
		( ( io->io_Error ) && ( io->io_Error != AUDIO_ERR_SHORT_WRITE ) ) ||
		( ( ! io->io_Error ) && ( io->io_Actual != io->io_Length ) ) )
	{
		DebugPrintF( "USB2 AHI: USB startup write failed, error %ld, wrote %lu of %lu bytes.\n",
			(LONG) io->io_Error, io->io_Actual, io->io_Length );

		for( slot = 1; slot < depth; slot++ )
		{
			AHI_DrainIO( requests[slot] );
		}

		return ( ( result != AHIE_OK ) ? result : AHIE_UNKNOWN );
	}

	return ( AHIE_OK );
}

// --

static ULONG
Playback_Run( struct Playback *play, struct IOStdReq **requests, ULONG depth, struct TimeRequest *timer )
{
	struct PlaybackSource source;
	struct PlaybackStats stats;
	struct IOStdReq *io;

	ULONG count;
	ULONG head;
	ULONG slot;
	ULONG phase;
	ULONG zeroWrites;
	ULONG result;
	BOOL sourceEnded;

	count = 0;
	head = 0;
	phase = 0;
	zeroWrites = 0;
	source.Offset = 0;
	source.Remaining = 0;
	source.Position = 0;
	source.Ready = FALSE;
	stats.Written = 0;
	stats.GapUS = 0;
	stats.SignalFound = FALSE;
	sourceEnded = FALSE;
	play->MixedVolume = -1;

	AHI_InitPlaybackFilter( & source.Filter, play->Audio->ahiac_MixFreq, play->Output.Format.SampleRate );

	result = Playback_StartOutput( play, requests, timer, depth, & phase, & stats );

	if ( result != AHIE_OK )
	{
		play->OutputFailed = result != AHIE_ABORTED;

		return ( result );
	}

	count = depth - 1;
	head = count ? 1 : 0;
	play->StartError = AHIE_OK;

	Signal( play->Parent, play->StartMask );

	while( ! ( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) )
	{
		while( ( count < depth ) && ( ! sourceEnded ) )
		{
			slot = ( head + count ) % depth;
			io = requests[slot];
			io->io_Command = ( depth > 1 ) ? AUDIO_CMD_QUEUE_WRITE : CMD_WRITE;
			io->io_Data = play->PCM + slot * play->BatchBytes;
			io->io_Offset = 0;

			io->io_Length = Playback_BatchBytes( play, & phase );

			if ( ( ! Playback_Fill( play, & source, io->io_Data, io->io_Length ) ) ||
				( SetSignal( 0, 0 ) & SIGBREAKF_CTRL_C ) )
			{
				sourceEnded = TRUE;

				break;
			}

			count++;

			SendIO( (APTR) io );
		}

		if ( ! count )
		{
			break;
		}

		io = requests[head];

		result = AHI_WaitIO( io, timer, TRUE );

		if ( result == AHIE_ABORTED )
		{
			break;
		}

		head = ( head + 1 ) % depth;
		count--;

		Playback_Account( play, io, & stats );

		zeroWrites = io->io_Actual ? 0 : zeroWrites + 1;

		if ( ( result != AHIE_OK ) || ( zeroWrites >= PLAYBACK_ZERO_WRITE_LIMIT ) ||
			( ( io->io_Error ) && ( io->io_Error != AUDIO_ERR_SHORT_WRITE ) ) ||
			( ( ! io->io_Error ) && ( io->io_Actual != io->io_Length ) ) )
		{
			play->OutputFailed = TRUE;

			DebugPrintF( "USB2 AHI: playback stopped, wait %lu, error %ld, wrote %lu of %lu bytes.\n",
				result, (LONG) io->io_Error, io->io_Actual, io->io_Length );

			break;
		}
	}

	// Let submitted PCM finish on Stop, with no further mixer callbacks.
	while( count )
	{
		io = requests[head];

		if ( play->OutputFailed )
		{
			AHI_DrainIO( io );
		}
		else
		{
			result = AHI_WaitIO( io, timer, FALSE );

			if ( ( result != AHIE_OK ) || ( ( io->io_Error ) && ( io->io_Error != AUDIO_ERR_SHORT_WRITE ) ) )
			{
				play->OutputFailed = TRUE;
			}
		}

		Playback_Account( play, io, & stats );

		head = ( head + 1 ) % depth;
		count--;
	}

	DebugPrintF( "USB2 AHI: playback finished, %lu bytes written, nonzero PCM %s, EHCI gaps %lu us.\n",
		stats.Written, stats.SignalFound ? "yes" : "no", stats.GapUS );

	return ( AHIE_OK );
}

// --

static int32
Playback_Entry( void )
{
	struct Task *task;
	struct Playback *play;
	struct MsgPort *port;
	struct IOStdReq *requests[PLAYBACK_QUEUE_DEPTH];
	struct IOStdReq *next;
	struct TimeRequest *timer;

	ULONG depth;
	ULONG index;
	ULONG result;

	task = FindTask( NULL );
	play = task->tc_UserData;
	result = AHIE_NOMEM;
	depth = 1;
	timer = NULL;

	ObtainSemaphore( & play->Lifetime );

	play->Worker = task;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto finished;
	}

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ),
		ASOIOR_ReplyPort, port, TAG_END );

	if ( ! timer )
	{
		goto finished;
	}

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, & timer->Request, 0 ) )
	{
		result = AHIE_UNKNOWN;

		goto finished;
	}

	requests[0] = play->Request;
	play->Request->io_Message.mn_ReplyPort = port;

	while( depth < play->WriteDepth )
	{
		next = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *next ),
			ASOIOR_ReplyPort, port, TAG_END );

		if ( ! next )
		{
			goto close_timer;
		}

		next->io_Device = play->Request->io_Device;
		next->io_Unit = play->Request->io_Unit;
		requests[depth++] = next;
	}

	result = Playback_Run( play, requests, depth, timer );

close_timer:
	for( index = 1; index < depth; index++ )
	{
		FreeSysObject( ASOT_IOREQUEST, requests[index] );
	}

	play->Request->io_Message.mn_ReplyPort = play->CallerPort;

	CloseDevice( & timer->Request );

finished:
	if ( timer )
	{
		FreeSysObject( ASOT_IOREQUEST, timer );
	}

	if ( port )
	{
		FreeSysObject( ASOT_PORT, port );
	}

	Forbid();

	play->Worker = NULL;

	if ( result != AHIE_OK )
	{
		play->StartError = result;

		Signal( play->Parent, play->StartMask );
	}

	ReleaseSemaphore( & play->Lifetime );

	// DOS will dismantle the process and release Forbid on return.
	return ( 0 );
}

// --

static ULONG
AHI_Stop( struct AHIsubIFace *self UNUSED, ULONG flags, struct AHIAudioCtrlDrv *audio )
{
	struct Playback *play;

	play = audio->ahiac_DriverData;

	if ( ! play )
	{
		return ( AHIE_OK );
	}

	if ( flags & AHISF_RECORD )
	{
		AHI_RecordStop( & play->Record );
	}

	if ( ! ( flags & AHISF_PLAY ) )
	{
		return ( AHIE_OK );
	}

	Forbid();

	if ( play->Worker )
	{
		Signal( play->Worker, SIGBREAKF_CTRL_C );
	}

	Permit();

	ObtainSemaphore( & play->Lifetime );

	ReleaseSemaphore( & play->Lifetime );

	FreeVec( play->PCM );

	FreeVec( play->MixedPCM );

	FreeVec( play->Mix );

	play->PCM = NULL;
	play->MixedPCM = NULL;
	play->Mix = NULL;

	return ( AHIE_OK );
}

// --

static ULONG
StartPlayback( struct AHIsubIFace *self, struct AHIAudioCtrlDrv *audio )
{
	struct Playback *play;
	struct Process *process;

	LONG signal;
	ULONG mixFrameBytes;
	ULONG pcmBytes;
	ULONG result;

	play = audio->ahiac_DriverData;

	if ( ! play->Request->io_Device )
	{
		return ( AHIE_HALFDUPLEX );
	}

	AHI_Stop( self, AHISF_PLAY, audio );

	if ( play->OutputFailed )
	{
		return ( AHIE_UNKNOWN );
	}

	switch( audio->ahiac_BuffType )
	{
		case AHIST_M16S: mixFrameBytes = 2; break;
		case AHIST_S16S:
		case AHIST_M32S: mixFrameBytes = 4; break;
		case AHIST_S32S: mixFrameBytes = 8; break;
		default: return ( AHIE_BADSAMPLETYPE );
	}

	if ( ( ! audio->ahiac_MixerFunc ) || ( audio->ahiac_MaxBuffSamples > audio->ahiac_BuffSize / mixFrameBytes ) ||
		( ! audio->ahiac_MaxBuffSamples ) || ( audio->ahiac_MaxBuffSamples > 65535 ) )
	{
		DebugPrintF( "USB2 AHI: mixer could not start, type %lu, hook %p, %lu bytes, max %lu frames.\n",
			audio->ahiac_BuffType, audio->ahiac_MixerFunc, audio->ahiac_BuffSize, audio->ahiac_MaxBuffSamples );

		return ( AHIE_BADSAMPLETYPE );
	}

	DebugPrintF( "USB2 AHI: %lu-bit mode, mixer buffer type %lu, %lu-bit USB playback.\n",
		play->ModeBits, audio->ahiac_BuffType, play->Output.Format.BitsPerSample );

	signal = AllocSignal( -1 );

	if ( signal < 0 )
	{
		return ( AHIE_NOMEM );
	}

	pcmBytes = audio->ahiac_MaxBuffSamples * play->Output.Format.Channels * sizeof( *play->MixedPCM );

	play->Mix = AllocVecTags( audio->ahiac_BuffSize, TAG_END );

	play->MixedPCM = AllocVecTags( pcmBytes, TAG_END );

	play->PCM = AllocVecTags( play->BatchBytes * play->WriteDepth, AVT_ClearWithValue,
		play->Output.Format.Encoding == AUDIO_ENCODING_PCM_U8 ? 0x80 : 0, TAG_END );

	play->Parent = FindTask( NULL );

	play->StartMask = 1UL << signal;
	play->StartError = AHIE_NOMEM;
	process = NULL;

	if ( ( play->Mix ) && ( play->MixedPCM ) && ( play->PCM ) )
	{
		process = play->DOS->CreateNewProcTags(
			NP_Entry, Playback_Entry,
			NP_Name, WORKER_NAME,
			NP_Priority, AUDIO_WORKER_PRIORITY,
			NP_UserData, play,
			TAG_END );
	}

	if ( process )
	{
		Wait( play->StartMask );
	}

	result = play->StartError;

	if ( result != AHIE_OK )
	{
		DebugPrintF( "USB2 AHI: could not start playback (AHI error %lu).\n", result );

		AHI_Stop( self, AHISF_PLAY, audio );
	}

	FreeSignal( signal );

	if ( result == AHIE_OK )
	{
		DebugPrintF( "USB2 AHI: playback started.\n" );
	}

	return ( result );
}

// --

static ULONG
AHI_Start( struct AHIsubIFace *self, ULONG flags, struct AHIAudioCtrlDrv *audio )
{
	struct Playback *play;

	ULONG input;
	ULONG result;
	BOOL retryPCM16;
	BOOL opened;

	play = audio->ahiac_DriverData;
	result = AHIE_OK;

	if ( ! play )
	{
		return ( AHIE_UNKNOWN );
	}

	if ( flags & AHISF_RECORD )
	{
		input = __atomic_load_n( & play->InputIndex, __ATOMIC_RELAXED );

		if ( ( input >= play->InputCount ) ||
			( ! AHI_EndpointSupportsRate( & play->Inputs[input], audio->ahiac_MixFreq ) ) )
		{
			return ( AHIE_HALFDUPLEX );
		}

		result = AHI_RecordStart( & play->Record, play->DOS, & play->Inputs[input] );
	}

	if ( ( result == AHIE_OK ) && ( flags & AHISF_PLAY ) )
	{
		retryPCM16 = ( ! play->OutputFailed ) && ( play->Output.Format.BitsPerSample != 16 );

		result = StartPlayback( self, audio );

		if ( ( result != AHIE_OK ) && ( retryPCM16 ) && ( play->OutputFailed ) )
		{
			DebugPrintF( "USB2 AHI: native startup failed, retrying PCM16.\n" );

			CloseDevice( (APTR) play->Request );

			play->Request->io_Device = NULL;

			if ( play->OutputSelection == AHI_OUTPUT_AUTO )
			{
				opened = TryAutomaticUSBPlayback( play, audio->ahiac_MixFreq, 16 );
			}
			else
			{
				opened = TryUSBPlayback( play, play->OutputUnit, audio->ahiac_MixFreq, 16 );
			}

			if ( opened )
			{
				play->OutputFailed = FALSE;

				result = StartPlayback( self, audio );
			}
		}

		if ( ( result != AHIE_OK ) && ( flags & AHISF_RECORD ) )
		{
			AHI_RecordStop( & play->Record );
		}
	}

	return ( result );
}

// --

static void
AHI_Free( struct AHIsubIFace *self, struct AHIAudioCtrlDrv *audio )
{
	struct Playback *play;

	play = audio->ahiac_DriverData;

	if ( ! play )
	{
		return;
	}

	AHI_Stop( self, AHISF_PLAY | AHISF_RECORD, audio );

	FreeVec( play->Record.Buffers[0] );

	FreeVec( play->Record.Buffers[1] );

	FreeVec( play->Inputs );

	if ( play->Request )
	{
		if ( play->Request->io_Device )
		{
			CloseDevice( (APTR) play->Request );
		}

		FreeSysObject( ASOT_IOREQUEST, play->Request );
	}

	if ( play->CallerPort )
	{
		FreeSysObject( ASOT_PORT, play->CallerPort );
	}

	if ( play->Utility )
	{
		DropInterface( (APTR) play->Utility );
	}

	if ( play->UtilityBase )
	{
		CloseLibrary( play->UtilityBase );
	}

	if ( play->DOS )
	{
		DropInterface( (APTR) play->DOS );
	}

	if ( play->DOSBase )
	{
		CloseLibrary( play->DOSBase );
	}

	audio->ahiac_DriverData = NULL;

	FreeVec( play );
}

// --

static BOOL
SelectUSBEncoding( struct IOStdReq *io, ULONG bits, ULONG rate )
{
	struct AudioEndpoint endpoint;

	U32 candidates[2];
	U32 formats;
	ULONG index;

	candidates[0] = AUDIO_ENCODING_PCM_S16LE;
	candidates[1] = 0;

	switch( bits )
	{
		case 8:
			candidates[0] = AUDIO_ENCODING_PCM_S8;
			candidates[1] = AUDIO_ENCODING_PCM_U8;
			break;
		case 24:
			candidates[0] = AUDIO_ENCODING_PCM_S24LE;
			candidates[1] = AUDIO_ENCODING_PCM_S24_IN_32LE;
			break;
		case 32:
			candidates[0] = AUDIO_ENCODING_PCM_S32LE;
			break;
	}

	formats = ~0U;
	io->io_Command = AUDIO_CMD_QUERY_ENDPOINT;
	io->io_Data = & endpoint;
	io->io_Length = sizeof( endpoint );

	if ( ( ! DoIO( (APTR) io ) ) && ( io->io_Actual == sizeof( endpoint ) ) && ( endpoint.Flags ) )
	{
		formats = endpoint.Flags;
	}

	for( index = 0; ( index < 2 ) && ( candidates[index] ); index++ )
	{
		if ( ( formats & AUDIO_ENDPOINT_ENCODING_BIT( candidates[index] ) ) &&
			( AHI_SetUSBEncoding( io, candidates[index], rate ) ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static BOOL
TryUSBPlayback( struct Playback *play, ULONG unit, ULONG rate, ULONG bits )
{
	struct IOStdReq *io;
	struct AudioPlaybackInfo *output;

	U64 samples;
	ULONG frameBytes;
	ULONG flags;
	S32 error;
	BOOL selectEncoding;

	io = play->Request;
	output = & play->Output;

	flags = AUDIO_OPEN_NO_RECONNECT | ( bits != 16 ? AUDIO_OPEN_NATIVE_PCM : 0 );
	selectEncoding = bits != 16;

	error = OpenDevice( AUDIO_DEVICE_NAME, unit, (APTR) io, flags );

	if ( ( error == IOERR_OPENFAIL ) && ( bits == 16 ) && ( play->ModeBits != 16 ) &&
		( unit != AUDIO_UNIT_FIRST_OUTPUT ) )
	{
		error = OpenDevice( AUDIO_DEVICE_NAME, unit, (APTR) io, flags | AUDIO_OPEN_NATIVE_PCM );
		selectEncoding = TRUE;
	}

	if ( error )
	{
		io->io_Device = NULL;

		if ( ( unit >= AUDIO_NATIVE_MAX_UNITS ) || ( error == IOERR_UNITBUSY ) )
		{
			DebugPrintF( "USB2 AHI: could not open USB output unit $%08lx (error %ld).\n", unit, error );
		}

		return ( FALSE );
	}

	if ( ( selectEncoding ) && ( ! SelectUSBEncoding( io, bits, rate ) ) )
	{
		goto close_output;
	}

	io->io_Command = AUDIO_CMD_GET_PLAYBACK_INFO;
	io->io_Data = output;
	io->io_Length = sizeof( *output );

	error = DoIO( (APTR) io );

	if ( ( ! error ) && ( io->io_Actual == sizeof( *output ) ) && ( rate ) &&
		( rate != output->Format.SampleRate ) )
	{
		// The backend checks the full rate range before programming the device.
		AHI_SetUSBRate( io, rate );

		io->io_Command = AUDIO_CMD_GET_PLAYBACK_INFO;
		io->io_Data = output;
		io->io_Length = sizeof( *output );

		error = DoIO( (APTR) io );
	}

	if ( ( ! error ) && ( io->io_Actual == sizeof( *output ) ) &&
		( AHI_CompatibleFormat( & output->Format ) ) &&
		( output->Format.BitsPerSample == bits ) &&
		( output->IntervalUS ) && ( output->PacketsPerWrite ) && ( output->MaxQueuedWrites ) )
	{
		frameBytes = AudioPCM_FrameBytes( & output->Format );
		samples = (U64) output->Format.SampleRate * output->IntervalUS;

		if ( ( samples >= 1000000U ) && ( samples <= (U64) ( output->Format.PacketBytes / frameBytes ) * 1000000U ) )
		{
			play->BatchSamples = samples * output->PacketsPerWrite;
			play->BatchBytes = ( ( play->BatchSamples + 999999U ) / 1000000U ) * frameBytes;
			play->WriteDepth = MIN( output->MaxQueuedWrites, PLAYBACK_QUEUE_DEPTH );
			play->OutputUnit = unit;

			return ( TRUE );
		}
	}

	DebugPrintF( "USB2 AHI: USB output has no compatible playback configuration (error %ld).\n", (LONG) io->io_Error );

close_output:
	CloseDevice( (APTR) io );

	io->io_Device = NULL;

	return ( FALSE );
}

// --

static BOOL
TryAutomaticUSBPlayback( struct Playback *play, ULONG rate, ULONG bits )
{
	ULONG unit;

	for( unit = AUDIO_PLAYBACK_UNIT_BASE; unit < AUDIO_MAX_UNITS; unit++ )
	{
		if ( TryUSBPlayback( play, unit, rate, bits ) )
		{
			return ( TRUE );
		}
	}

	if ( bits != 16 )
	{
		for( unit = AUDIO_NATIVE_OUTPUT_BASE; unit < AUDIO_NATIVE_MAX_UNITS; unit++ )
		{
			if ( TryUSBPlayback( play, unit, rate, bits ) )
			{
				return ( TRUE );
			}
		}
	}

	return ( FALSE );
}

// --

static BOOL
OpenUSBPlayback( struct Playback *play, ULONG rate )
{
	struct AudioEndpointRequest *request;
	struct AudioEndpoint *entries;
	const struct AudioEndpoint *output;
	enum AHIOutputSelection selection;

	char id[AUDIO_ENDPOINT_ID_SIZE];
	ULONG unit;
	ULONG count;
	BOOL result;

	request = (APTR) play->Request;

	selection = AHI_OutputPreference( play->DOS, id );
	play->OutputSelection = selection;

	switch( selection )
	{
		case AHI_OUTPUT_FIRST:
		{
			if ( play->ModeBits == 16 )
			{
				return ( TryUSBPlayback( play, AUDIO_UNIT_FIRST_OUTPUT, rate, 16 ) );
			}

			entries = AHI_EnumerateEndpoints( & count );

			output = AHI_SelectOutput( entries, count, selection, id, play->ModeBits );

			result = FALSE;

			if ( output )
			{
				unit = output->LegacyUnit;

				if ( output->ID[0] )
				{
					request->Version = AUDIO_ENDPOINT_VERSION;
					request->Direction = AUDIO_ENDPOINT_OUTPUT;
					unit = AUDIO_UNIT_ENDPOINT;

					CopyMem( (APTR) output->ID, request->ID, sizeof( request->ID ) );
				}

				result = ( TryUSBPlayback( play, unit, rate, play->ModeBits ) ) ||
					( TryUSBPlayback( play, unit, rate, 16 ) );
			}
			else
			{
				result = TryUSBPlayback( play, AUDIO_UNIT_FIRST_OUTPUT, rate, 16 );
			}

			FreeVec( entries );

			return ( result );
		}

		case AHI_OUTPUT_NAMED:
		{
			request->Version = AUDIO_ENDPOINT_VERSION;
			request->Direction = AUDIO_ENDPOINT_OUTPUT;

			CopyMem( id, request->ID, sizeof( id ) );

			return ( ( TryUSBPlayback( play, AUDIO_UNIT_ENDPOINT, rate, play->ModeBits ) ) ||
				( ( play->ModeBits != 16 ) && ( TryUSBPlayback( play, AUDIO_UNIT_ENDPOINT, rate, 16 ) ) ) );
		}

		case AHI_OUTPUT_AUTO:
		{
			return ( ( TryAutomaticUSBPlayback( play, rate, play->ModeBits ) ) ||
				( ( play->ModeBits != 16 ) && ( TryAutomaticUSBPlayback( play, rate, 16 ) ) ) );
		}

		default:
		{
			break;
		}
	}

	return ( FALSE );
}

// --

static ULONG
InputForRate( const struct AudioEndpoint *entries, ULONG count, ULONG rate )
{
	ULONG index;

	for( index = 0; index < count; index++ )
	{
		if ( AHI_EndpointSupportsRate( & entries[index], rate ) )
		{
			break;
		}
	}

	return ( index );
}

// --

static ULONG
FilterInputs( struct AudioEndpoint *entries, ULONG count )
{
	ULONG index;
	ULONG input;

	input = 0;

	for( index = 0; index < count; index++ )
	{
		if ( ( entries[index].Direction != AUDIO_ENDPOINT_INPUT ) ||
			( ! AHI_CompatibleFormat( & entries[index].DefaultFormat ) ) )
		{
			continue;
		}

		if ( input != index )
		{
			CopyMem( & entries[index], & entries[input], sizeof( *entries ) );
		}

		input++;
	}

	return ( input );
}

// --

static BOOL
ModeTag( const struct TagItem *tag, ULONG key )
{
	while( ( tag ) && ( tag->ti_Tag != TAG_DONE ) )
	{
		if ( tag->ti_Tag == key )
		{
			return ( tag->ti_Data != 0 );
		}

		switch( tag->ti_Tag )
		{
			case TAG_MORE:
				tag = (const struct TagItem *) tag->ti_Data;
				break;

			case TAG_SKIP:
				tag += tag->ti_Data + 1;
				break;

			default:
				tag++;
				break;
		}
	}

	return ( FALSE );
}

// --

static ULONG
PlaybackModeBits( const struct TagItem *tags )
{
	if ( ModeTag( tags, USB2_AHI_HIFI32_MODE_TAG ) )
	{
		return ( 32 );
	}

	if ( ModeTag( tags, USB2_AHI_HIFI24_MODE_TAG ) )
	{
		return ( 24 );
	}

	return ( ModeTag( tags, USB2_AHI_PCM8_MODE_TAG ) ? 8 : 16 );
}

// --

static ULONG
NearestRateIndex( const struct AHIRates *rates, ULONG requested )
{
	ULONG index;
	ULONG best;
	ULONG distance;
	ULONG closest;

	best = 0;
	closest = ~0UL;

	for( index = 0; index < rates->Count; index++ )
	{
		distance = MAX( rates->Values[index], requested ) - MIN( rates->Values[index], requested );

		if ( distance < closest )
		{
			best = index;
			closest = distance;
		}
	}

	return ( best );
}

// --

static ULONG
AHI_Alloc( struct AHIsubIFace *self, struct TagItem *tags, struct AHIAudioCtrlDrv *audio )
{
	struct Playback *play;

	ULONG count;
	ULONG input;
	ULONG rate;
	ULONG flags;

	AHI_Free( self, audio );

	play = AllocVecTags( sizeof( *play ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! play )
	{
		return ( AHISF_ERROR );
	}

	play->Audio = audio;
	play->Record.Audio = audio;
	play->Record.Gain = USB2_AHI_GAIN_UNITY;
	play->Volume = OUTPUT_VOLUME_DEFAULT;
	audio->ahiac_DriverData = play;

	InitSemaphore( & play->Lifetime );

	InitSemaphore( & play->Record.Lifetime );

	play->DOSBase = OpenLibrary( "dos.library", 53 );

	play->UtilityBase = OpenLibrary( "utility.library", 50 );

	if ( ( ! play->DOSBase ) || ( ! play->UtilityBase ) )
	{
		goto failed;
	}

	play->DOS = (APTR) GetInterface( play->DOSBase, "main", 1, NULL );

	play->Utility = (APTR) GetInterface( play->UtilityBase, "main", 1, NULL );

	play->CallerPort = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ( ! play->DOS ) || ( ! play->Utility ) || ( ! play->CallerPort ) )
	{
		goto failed;
	}

	play->Request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( struct AudioEndpointRequest ),
		ASOIOR_ReplyPort, play->CallerPort, TAG_END );

	if ( ! play->Request )
	{
		goto failed;
	}

	rate = audio->ahiac_MixFreq;
	flags = AHISF_MIXING | AHISF_TIMING | AHISF_KNOWSTEREO;
	play->Record.Utility = play->Utility;
	play->ModeBits = PlaybackModeBits( tags );

	if ( play->ModeBits >= 24 )
	{
		flags |= AHISF_KNOWHIFI;
	}

	play->Inputs = AHI_EnumerateEndpoints( & count );

	play->InputCount = FilterInputs( play->Inputs, count );

	if ( ! ModeTag( tags, USB2_AHI_CAPTURE_MODE_TAG ) )
	{
		rate = PlaybackRates.Values[NearestRateIndex( & PlaybackRates, rate ? rate : USB2_AHI_DEFAULT_RATE )];

		if ( ! OpenUSBPlayback( play, rate ) )
		{
			DebugPrintF( "USB2 AHI: no compatible USB output available.\n" );

			goto failed;
		}

		DebugPrintF( "USB2 AHI: opened USB %04lx:%04lx, %lu Hz USB, %lu Hz AHI, %lu channels, %lu-bit PCM encoding %lu.\n",
			play->Output.Format.VendorID, play->Output.Format.DeviceID, play->Output.Format.SampleRate,
			rate, play->Output.Format.Channels, play->Output.Format.BitsPerSample, play->Output.Format.Encoding );

		if ( play->Output.Format.BitsPerSample != play->ModeBits )
		{
			DebugPrintF( "USB2 AHI: %lu-bit mode using %lu-bit USB playback.\n",
				play->ModeBits, play->Output.Format.BitsPerSample );
		}
	}
	else
	{
		if ( ! play->InputCount )
		{
			DebugPrintF( "USB2 AHI: no compatible USB input.\n" );

			goto failed;
		}

		AHI_GetInputRates( & play->Rates, play->Inputs, play->InputCount );

		rate = play->Rates.Values[NearestRateIndex( & play->Rates,
			rate ? rate : play->Inputs[0].DefaultFormat.SampleRate )];
	}

	audio->ahiac_MixFreq = rate;

	input = InputForRate( play->Inputs, play->InputCount, rate );

	if ( input < play->InputCount )
	{
		play->InputIndex = input;
		flags |= AHISF_CANRECORD;
	}

	return ( flags );

failed:
	DebugPrintF( "USB2 AHI: audio allocation failed.\n" );

	AHI_Free( self, audio );

	return ( AHISF_ERROR );
}

// --

static enum AHIOutputSelection
DiscoverOutput( char *id )
{
	struct Task *task;
	struct Library *base;
	struct DOSIFace *dos;
	enum AHIOutputSelection selection;

	task = FindTask( NULL );

	if ( task->tc_Node.ln_Type != NT_PROCESS )
	{
		return ( AHI_OUTPUT_INVALID );
	}

	base = OpenLibrary( "dos.library", 53 );

	if ( ! base )
	{
		return ( AHI_OUTPUT_INVALID );
	}

	dos = (APTR) GetInterface( base, "main", 1, NULL );
	selection = AHI_OUTPUT_INVALID;

	if ( dos )
	{
		selection = AHI_OutputPreference( dos, id );

		DropInterface( (APTR) dos );
	}

	CloseLibrary( base );

	return ( selection );
}

// --

static LONG
RateAttribute( const struct AHIRates *rates, ULONG attribute, LONG argument, LONG fallback )
{
	if ( ! rates->Count )
	{
		return ( attribute == AHIDB_Frequencies ? 0 : fallback );
	}

	switch( attribute )
	{
		case AHIDB_Frequencies:
			return ( rates->Count );

		case AHIDB_Frequency:
			return ( rates->Values[MIN( (ULONG) MAX( argument, 0 ), rates->Count - 1 )] );

		case AHIDB_MinMixFreq:
			return ( rates->Values[0] );

		case AHIDB_MaxMixFreq:
			return ( rates->Values[rates->Count - 1] );

		case AHIDB_Index:
			return ( NearestRateIndex( rates, MAX( argument, 0 ) ) );
	}

	return ( fallback );
}

// --

static LONG
ModeAttribute( struct Playback *play, const struct TagItem *tags, ULONG attribute, LONG argument, LONG fallback, ULONG rate )
{
	static const char * const names[] =
	{
		"USB input 1", "USB input 2", "USB input 3", "USB input 4",
		"USB input 5", "USB input 6", "USB input 7", "USB input 8",
		"USB input 9", "USB input 10", "USB input 11", "USB input 12",
		"USB input 13", "USB input 14", "USB input 15", "USB input 16",
		"USB input 17", "USB input 18", "USB input 19", "USB input 20",
		"USB input 21", "USB input 22", "USB input 23", "USB input 24",
		"USB input 25", "USB input 26", "USB input 27", "USB input 28",
		"USB input 29", "USB input 30", "USB input 31", "USB input 32"
	};

	struct AudioEndpoint *entries;
	const struct AudioEndpoint *output;
	const struct AHIRates *available;
	struct AHIRates rates;
	enum AHIOutputSelection selection;

	char id[AUDIO_ENDPOINT_ID_SIZE];
	ULONG count;
	ULONG inputs;
	ULONG index;
	ULONG bits;
	BOOL playback;
	BOOL capture;
	BOOL record;

	capture = play ? ! play->Request->io_Device : ModeTag( tags, USB2_AHI_CAPTURE_MODE_TAG );

	if ( ! capture )
	{
		switch( attribute )
		{
			case AHIDB_Frequencies:
			case AHIDB_Frequency:
			case AHIDB_Index:
			case AHIDB_MinMixFreq:
			case AHIDB_MaxMixFreq:
				return ( RateAttribute( & PlaybackRates, attribute, argument, fallback ) );
		}
	}

	if ( play )
	{
		available = & play->Rates;
		inputs = play->InputCount;
		playback = play->Request->io_Device != NULL;
		index = __atomic_load_n( & play->InputIndex, __ATOMIC_RELAXED );

		record = ( index < inputs ) && ( AHI_EndpointSupportsRate( & play->Inputs[index], rate ) );
	}
	else
	{
		selection = AHI_OUTPUT_INVALID;

		if ( ! capture )
		{
			selection = DiscoverOutput( id );
		}

		entries = AHI_EnumerateEndpoints( & count );

		bits = PlaybackModeBits( tags );

		output = AHI_SelectOutput( entries, count, selection, id, bits );

		if ( ( ! output ) && ( bits != 16 ) )
		{
			output = AHI_SelectOutput( entries, count, selection, id, 16 );
		}

		playback = output != NULL;
		available = & rates;

		inputs = FilterInputs( entries, count );

		AHI_GetInputRates( & rates, entries, inputs );

		if ( capture )
		{
			record = inputs != 0;
		}
		else if ( rate )
		{
			rate = PlaybackRates.Values[NearestRateIndex( & PlaybackRates, rate )];
			record = playback && ( InputForRate( entries, inputs, rate ) < inputs );
		}
		else
		{
			record = FALSE;

			for( index = 0; ( playback ) && ( ! record ) && ( index < PlaybackRates.Count ); index++ )
			{
				record = InputForRate( entries, inputs, PlaybackRates.Values[index] ) < inputs;
			}
		}

		FreeVec( entries );
	}

	switch( attribute )
	{
		case AHIDB_Record: return ( record );
		case AHIDB_FullDuplex: return ( ( record ) && ( playback ) );
		case AHIDB_Inputs: return ( inputs );
		case AHIDB_Input:
			return ( ( ( argument >= 0 ) && ( (ULONG) argument < inputs ) ) ? (LONG) names[argument] : fallback );
		case AHIDB_MaxRecordSamples: return ( record ? (LONG) USB2_AHI_RECORD_CALLBACK_FRAMES : fallback );
		case AHIDB_MinInputGain: return ( record ? 0 : USB2_AHI_GAIN_UNITY );
		case AHIDB_MaxInputGain: return ( USB2_AHI_GAIN_UNITY );
	}

	return ( RateAttribute( available, attribute, argument, fallback ) );
}

// --

static LONG
AHI_GetAttr( struct AHIsubIFace *self UNUSED, ULONG attribute, LONG argument,
	LONG fallback, struct TagItem *tags, struct AHIAudioCtrlDrv *audio )
{
	struct Playback *play;

	BOOL capture;
	ULONG rate;
	ULONG batchUS;
	ULONG maxSamples;

	play = audio ? audio->ahiac_DriverData : NULL;
	capture = play ? ! play->Request->io_Device : ModeTag( tags, USB2_AHI_CAPTURE_MODE_TAG );
	rate = audio ? audio->ahiac_MixFreq : 0;

	switch( attribute )
	{
		case AHIDB_Bits:
			return ( play && ! capture ? play->Output.Format.BitsPerSample :
				PlaybackModeBits( tags ) );
		case AHIDB_MaxChannels: return 128;
		case AHIDB_Frequencies:
		case AHIDB_Frequency:
		case AHIDB_Index:
		case AHIDB_MinMixFreq:
		case AHIDB_MaxMixFreq:
		case AHIDB_Record:
		case AHIDB_FullDuplex:
		case AHIDB_Inputs:
		case AHIDB_Input:
		case AHIDB_MaxRecordSamples:
		case AHIDB_MinInputGain:
		case AHIDB_MaxInputGain:
			return ( ModeAttribute( play, tags, attribute, argument, fallback, rate ) );
		case AHIDB_MaxPlaySamples:
		{
			if ( capture )
			{
				return ( fallback );
			}

			batchUS = play ? play->Output.IntervalUS * play->Output.PacketsPerWrite : USB2_AHI_MAX_BATCH_US;
			rate = rate ? rate : USB2_AHI_DEFAULT_RATE;
			maxSamples = audio ? audio->ahiac_MaxBuffSamples : (ULONG) MAX( fallback, 0 );

			return ( maxSamples + ( (U64) rate * batchUS + 999999U ) / 1000000U );
		}
		case AHIDB_Realtime: return TRUE;
		case AHIDB_MinOutputVolume: return ( capture ? USB2_AHI_GAIN_UNITY : 0 );
		case AHIDB_MaxOutputVolume: return ( OUTPUT_VOLUME_FULL );
		case AHIDB_Outputs: return ( capture ? 0 : 1 );
		case AHIDB_Output: return ( ( ! capture ) && ( argument == 0 ) ? (LONG) OUTPUT_NAME : fallback );
		case AHIDB_Author: return (LONG) "Rene W. Olsen";
		case AHIDB_Copyright: return (LONG) "GPL 3.0 or later";
		case AHIDB_Version: return (LONG) DRIVER_ID;
	}

	return ( fallback );
}

// --

static void
AHI_Disable( struct AHIsubIFace *self UNUSED, struct AHIAudioCtrlDrv *audio UNUSED )
{
	Forbid();
}
static void
AHI_Enable( struct AHIsubIFace *self UNUSED, struct AHIAudioCtrlDrv *audio UNUSED )
{
	Permit();
}
static ULONG
AHI_Update( struct AHIsubIFace *self UNUSED, ULONG flags UNUSED, struct AHIAudioCtrlDrv *audio UNUSED )
{
	return ( AHIE_OK );
}
static ULONG
AHI_SetVol( struct AHIsubIFace *s UNUSED, UWORD c UNUSED, Fixed v UNUSED, sposition p UNUSED, struct AHIAudioCtrlDrv *a UNUSED, ULONG f UNUSED )
{
	return ( AHIS_UNKNOWN );
}
static ULONG
AHI_SetFreq( struct AHIsubIFace *s UNUSED, UWORD c UNUSED, ULONG r UNUSED, struct AHIAudioCtrlDrv *a UNUSED, ULONG f UNUSED )
{
	return ( AHIS_UNKNOWN );
}
static ULONG
AHI_SetSound( struct AHIsubIFace *s UNUSED, UWORD c UNUSED, UWORD n UNUSED, ULONG o UNUSED, LONG l UNUSED, struct AHIAudioCtrlDrv *a UNUSED, ULONG f UNUSED )
{
	return ( AHIS_UNKNOWN );
}
static ULONG
AHI_SetEffect( struct AHIsubIFace *s UNUSED, APTR e UNUSED, struct AHIAudioCtrlDrv *a UNUSED )
{
	return ( AHIS_UNKNOWN );
}
static ULONG
AHI_LoadSound( struct AHIsubIFace *s UNUSED, UWORD n UNUSED, ULONG t UNUSED, APTR i UNUSED, struct AHIAudioCtrlDrv *a UNUSED )
{
	return ( AHIS_UNKNOWN );
}
static ULONG
AHI_UnloadSound( struct AHIsubIFace *s UNUSED, UWORD n UNUSED, struct AHIAudioCtrlDrv *a UNUSED )
{
	return ( AHIS_UNKNOWN );
}
static LONG
AHI_HardwareControl( struct AHIsubIFace *self UNUSED, ULONG attribute, LONG value, struct AHIAudioCtrlDrv *audio )
{
	struct Playback *play;

	BOOL playback;

	play = audio ? audio->ahiac_DriverData : NULL;

	if ( ! play )
	{
		return ( FALSE );
	}

	playback = play->Request->io_Device != NULL;

	switch( attribute )
	{
		case AHIC_OutputVolume:
		{
			if ( ! playback )
			{
				return ( FALSE );
			}

			value = MAX( 0, MIN( value, OUTPUT_VOLUME_FULL ) );

			__atomic_store_n( & play->Volume, value, __ATOMIC_RELAXED );

			return ( TRUE );
		}

		case AHIC_OutputVolume_Query:
		{
			return ( playback ? __atomic_load_n( & play->Volume, __ATOMIC_RELAXED ) : OUTPUT_VOLUME_FULL );
		}

		case AHIC_InputGain:
		{
			if ( ! play->InputCount )
			{
				return ( FALSE );
			}

			value = MAX( 0, MIN( value, USB2_AHI_GAIN_UNITY ) );

			__atomic_store_n( & play->Record.Gain, value, __ATOMIC_RELAXED );

			return ( TRUE );
		}

		case AHIC_InputGain_Query:
		{
			return ( __atomic_load_n( & play->Record.Gain, __ATOMIC_RELAXED ) );
		}

		case AHIC_Input:
		{
			if ( ( value < 0 ) || ( (ULONG) value >= play->InputCount ) )
			{
				return ( FALSE );
			}

			if ( __atomic_load_n( & play->Record.Worker, __ATOMIC_RELAXED ) )
			{
				return ( (ULONG) value == __atomic_load_n( & play->InputIndex, __ATOMIC_RELAXED ) );
			}

			__atomic_store_n( & play->InputIndex, value, __ATOMIC_RELAXED );

			return ( TRUE );
		}

		case AHIC_Input_Query:
		{
			return ( __atomic_load_n( & play->InputIndex, __ATOMIC_RELAXED ) );
		}

		case AHIC_Output:
		{
			return ( ( playback ) && ( value == 0 ) );
		}

		case AHIC_Output_Query:
		{
			return ( 0 );
		}
	}

	return ( FALSE );
}

// --

struct AHIBase
{
	struct Library Library;
	BPTR SegList;
};

static uint32
Interface_Obtain( struct Interface *self )
{
	return ( self->Data.RefCount++ );
}

static uint32
Interface_Release( struct Interface *self )
{
	return ( self->Data.RefCount-- );
}

static struct Library *
Library_Open( struct LibraryManagerInterface *self, ULONG version )
{
	struct Library *base;

	base = self->Data.LibBase;

	if ( version > base->lib_Version )
	{
		return ( NULL );
	}

	base->lib_OpenCnt++;
	base->lib_Flags &= ~LIBF_DELEXP;

	return ( base );
}

static BPTR
Library_Expunge( struct LibraryManagerInterface *self )
{
	struct AHIBase *base;
	BPTR seglist;

	base = (APTR) self->Data.LibBase;

	if ( base->Library.lib_OpenCnt )
	{
		base->Library.lib_Flags |= LIBF_DELEXP;

		return ( 0 );
	}

	seglist = base->SegList;

	Remove( & base->Library.lib_Node );

	DeleteLibrary( & base->Library );

	return ( seglist );
}

static BPTR
Library_Close( struct LibraryManagerInterface *self )
{
	struct Library *base;

	base = self->Data.LibBase;
	base->lib_OpenCnt--;

	if ( ( ! base->lib_OpenCnt ) && ( base->lib_Flags & LIBF_DELEXP ) )
	{
		return ( Library_Expunge( self ) );
	}

	return ( 0 );
}

static struct AHIBase *
Library_Init( struct AHIBase *base, BPTR seglist, struct ExecIFace *exec )
{
	IExec = exec;
	base->SegList = seglist;
	base->Library.lib_Node.ln_Type = NT_LIBRARY;
	base->Library.lib_Node.ln_Name = DRIVER_NAME;
	base->Library.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
	base->Library.lib_Version = 6;
	base->Library.lib_Revision = DRIVER_REVISION;
	base->Library.lib_IdString = DRIVER_ID;

	return ( base );
}

static const APTR ManagerVectors[] =
{
	Interface_Obtain, Interface_Release, NULL, NULL,
	Library_Open, Library_Close, Library_Expunge, NULL, (APTR) -1
};

static const APTR AHIVectors[] =
{
	Interface_Obtain, Interface_Release, NULL, NULL,
	AHI_Alloc, AHI_Free, AHI_Disable, AHI_Enable, AHI_Start, AHI_Update, AHI_Stop,
	AHI_SetVol, AHI_SetFreq, AHI_SetSound, AHI_SetEffect, AHI_LoadSound, AHI_UnloadSound,
	AHI_GetAttr, AHI_HardwareControl, (APTR) -1
};

static const struct TagItem ManagerTags[] =
{
	{ MIT_Name, (Tag) "__library" },
	{ MIT_VectorTable, (Tag) ManagerVectors },
	{ MIT_Version, 1 },
	{ TAG_END, 0 }
};

static const struct TagItem AHITags[] =
{
	{ MIT_Name, (Tag) "main" },
	{ MIT_VectorTable, (Tag) AHIVectors },
	{ MIT_Version, 1 },
	{ TAG_END, 0 }
};

static const APTR Interfaces[] = { (APTR) ManagerTags, (APTR) AHITags, NULL };

static const struct TagItem InitTags[] =
{
	{ CLT_DataSize, sizeof( struct AHIBase ) },
	{ CLT_Interfaces, (Tag) Interfaces },
	{ CLT_InitFunc, (Tag) Library_Init },
	{ CLT_NoLegacyIFace, TRUE },
	{ TAG_END, 0 }
};

static const USED char VersionTag[] = "\0$VER: " DRIVER_ID;

static const USED struct Resident Resident =
{
	RTC_MATCHWORD, (APTR) & Resident, (APTR) ( & Resident + 1 ),
	RTF_NATIVE | RTF_AUTOINIT, 6, NT_LIBRARY, 0,
	DRIVER_NAME, DRIVER_ID, (APTR) InitTags
};

int
_start( void )
{
	return ( RETURN_FAIL );
}

// --
