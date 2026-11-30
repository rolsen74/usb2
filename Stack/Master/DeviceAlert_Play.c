
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "Master.h"
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/soundclass.h>
#include <devices/ahi.h>
#include <interfaces/datatypes.h>

// --

#define ALERT_RATE 16000U
#define ALERT_NOTE_SAMPLES ( ALERT_RATE * 140 / 1000 )
#define ALERT_NOTE_OFFSET ( ALERT_RATE * 78 / 1000 )
#define ALERT_ATTACK_SAMPLES ( ALERT_RATE * 7 / 1000 )
#define ALERT_SAMPLES ( ALERT_NOTE_OFFSET + ALERT_NOTE_SAMPLES )

// --

SEC_CODE static S32
Chime_Wave( U32 phase )
{
	S32 position;
	S32 wave;

	position = phase & 0x7fff;
	wave = position * ( 32768 - position ) / 32768;

	return ( ( phase & 0x8000 ) ? -wave : wave );
}

// --

SEC_CODE static void
Mix_Chime_Note( S16 *samples, U32 frequency, U32 volume )
{
	U32 index;
	U32 step;
	U32 phase;
	U32 attack;
	U32 decay;
	U32 envelope;
	S32 sample;

	step = frequency * 65536 / ALERT_RATE;
	phase = 0;

	for ( index = 0; index < ALERT_NOTE_SAMPLES; index++ )
	{
		attack = MIN( 256, index * 256 / ALERT_ATTACK_SAMPLES );
		decay = ( ALERT_NOTE_SAMPLES - 1 - index ) * 256 / ALERT_NOTE_SAMPLES;
		envelope = attack * decay * decay / 65536;

		sample = Chime_Wave( phase ) + Chime_Wave( phase * 2 ) * (S32) decay / 1024;

		samples[index] += sample * (S32) ( envelope * volume ) / 65536;
		phase = ( phase + step ) & 0xffff;
	}
}

// --

SEC_CODE static void
Render_Chime( S16 *samples, S32 added )
{
	U32 index;

	for ( index = 0; index < ALERT_SAMPLES; index++ )
	{
		samples[index] = 0;
	}

	Mix_Chime_Note( samples, added ? 659 : 784, added ? 174 : 183 );

	Mix_Chime_Note( samples + ALERT_NOTE_OFFSET, added ? 988 : 523, added ? 224 : 148 );
}

// --

SEC_CODE static S32
Play_Tone( struct ExecIFace *IExec, S32 added )
{
	struct MsgPort *port;
	struct AHIRequest *request;
	struct IORequest *io;

	S16 samples[ALERT_SAMPLES];
	S32 interrupted;
	U32 mask;

	interrupted = FALSE;

	port = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( TRUE );
	}

	request = IExec->AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ),
		ASOIOR_ReplyPort, port, TAG_END );

	if ( ! request )
	{
		IExec->FreeSysObject( ASOT_PORT, port );

		return ( TRUE );
	}

	io = (PTR) &request->ahir_Std;
	request->ahir_Version = 4;

	if ( ! IExec->OpenDevice( AHINAME, AHI_DEFAULT_UNIT, io, 0 ) )
	{
		Render_Chime( samples, added );

		request->ahir_Type = AHIST_M16S;
		request->ahir_Frequency = ALERT_RATE;
		request->ahir_Volume = 0x8000;
		request->ahir_Position = 0x8000;
		request->ahir_Link = NULL;
		request->ahir_Std.io_Command = CMD_WRITE;
		request->ahir_Std.io_Data = samples;
		request->ahir_Std.io_Length = sizeof( samples );

		IExec->SendIO( io );

		while ( ! IExec->CheckIO( io ) )
		{
			mask = IExec->Wait( ( 1UL << port->mp_SigBit ) | SIGBREAKF_CTRL_C );

			if ( mask & SIGBREAKF_CTRL_C )
			{
				interrupted = TRUE;

				if ( ! IExec->CheckIO( io ) )
				{
					IExec->AbortIO( io );
				}

				break;
			}
		}

		IExec->WaitIO( io );

		IExec->CloseDevice( io );
	}

	IExec->FreeSysObject( ASOT_IOREQUEST, request );

	IExec->FreeSysObject( ASOT_PORT, port );

	return ( ! interrupted );
}

// --

enum SoundFileResult
{
	SoundFile_Unavailable,
	SoundFile_Complete,
	SoundFile_Interrupted
};

SEC_CODE static enum SoundFileResult
Play_Sound_File( struct ExecIFace *IExec, const char *path )
{
	struct Library *base;
	struct DataTypesIFace *datatypes;
	struct dtTrigger trigger;
	struct Task *task;
	enum SoundFileResult result;

	Object *object;
	S32 signal;
	U32 mask;

	result = SoundFile_Unavailable;

	base = IExec->OpenLibrary( "datatypes.library", 50 );

	if ( ! base )
	{
		return ( result );
	}

	datatypes = (PTR) IExec->GetInterface( base, "main", 1, NULL );

	if ( ! datatypes )
	{
		goto close;
	}

	signal = IExec->AllocSignal( -1 );

	if ( signal < 0 )
	{
		goto drop;
	}

	task = IExec->FindTask( NULL );

	object = datatypes->NewDTObject( path, DTA_SourceType, DTST_FILE, DTA_GroupID, GID_SOUND,
		SDTA_SignalTask, task, SDTA_SignalBitNumber, signal, SDTA_Cycles, 1, TAG_END );

	if ( object )
	{
		trigger.MethodID = DTM_TRIGGER;
		trigger.dtt_GInfo = NULL;
		trigger.dtt_Function = STM_PLAY;
		trigger.dtt_Data = NULL;

		if ( datatypes->DoDTMethodA( object, NULL, NULL, (PTR) &trigger ) )
		{
			mask = IExec->Wait( ( 1UL << signal ) | SIGBREAKF_CTRL_C );

			result = ( mask & SIGBREAKF_CTRL_C ) ? SoundFile_Interrupted : SoundFile_Complete;
		}

		datatypes->DisposeDTObject( object );
	}

	IExec->FreeSignal( signal );

drop:
	IExec->DropInterface( (PTR) datatypes );

close:
	IExec->CloseLibrary( base );

	return ( result );
}

// --

SEC_CODE S32
Master_Play_Device_Alert( struct ExecIFace *IExec, S32 added, const char *path )
{
	enum SoundFileResult result;

	if ( *path )
	{
		result = Play_Sound_File( IExec, path );

		if ( result != SoundFile_Unavailable )
		{
			return ( result == SoundFile_Complete );
		}
	}

	return ( Play_Tone( IExec, added ) );
}

// --
