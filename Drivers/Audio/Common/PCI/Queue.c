
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIAudio.h"
#include <devices/usb2pcm.h>

// --

U32
PCIAudio_Now( struct PCIAudioBase *base )
{
	struct TimeVal time;

	base->Timer->GetUpTime( &time );

	return ( time.Seconds * 1000000U + time.Microseconds );
}

// --

// Playback state and queued requests are protected by base->Lock.
void
PCIAudio_Retire( struct PCIAudioBase *base, U32 bytes, S8 error )
{
	struct PCIAudioWrite *write;
	struct IOStdReq *request;
	static const struct AudioFormat format = { .Encoding = AUDIO_ENCODING_PCM_S16LE, .Channels = 2 };

	U32 peak;

	write = &base->Writes[base->Head % PCI_AUDIO_BUFFER_SLOTS];
	request = write->Request;
	base->Head = ( base->Head + 1 ) & PCI_AUDIO_INDEX_MASK;
	base->Count--;
	request->io_Actual += bytes;

	if ( ( ! error ) && ( bytes >= PCI_AUDIO_FRAME_BYTES ) && ( base->AudioControl ) )
	{
		peak = AudioPCM_Peak( &format, (const U8 *) request->io_Data + write->Offset, MIN( bytes, write->Length ) );

		if ( peak != ~0U )
		{
			base->AudioControl->SetAudioAttr( 0, USB2Tag_Attr_AudioPlaybackPeak, &peak, sizeof( peak ) );
		}
	}

	if ( ! base->Ordinary )
	{
		request->io_Error = error;

		base->Exec->ReplyMsg( (PTR) request );
	}
}

// --

void
PCIAudio_FinishOrdinary( struct PCIAudioBase *base, S8 error )
{
	struct IOStdReq *request;

	request = base->Ordinary;
	base->Ordinary = NULL;
	request->io_Error = error;

	base->Exec->ReplyMsg( (PTR) request );
}

// --

void
PCIAudio_FillOrdinary( struct PCIAudioBase *base )
{
	struct IOStdReq *request;

	U32 length;

	request = base->Ordinary;

	while( ( base->Count < AUDIO_MAX_QUEUED_WRITES ) && ( base->Submitted < request->io_Length ) )
	{
		length = request->io_Length - base->Submitted;

		if ( length > PCI_AUDIO_BLOCK_BYTES )
		{
			length = PCI_AUDIO_BLOCK_BYTES;
		}

		PCIAudio_Submit( base, request, base->Submitted, length );

		base->Submitted += length;
	}
}

// --

BOOL
PCIAudio_Queue( struct PCIAudioBase *base, struct IOStdReq *request )
{
	BOOL ordinary;

	ordinary = request->io_Command == CMD_WRITE;

	if ( ( ! request->io_Data ) || ( ! request->io_Length ) || ( request->io_Length % PCI_AUDIO_FRAME_BYTES ) ||
		( ( ! ordinary ) && ( request->io_Length > PCI_AUDIO_BLOCK_BYTES ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		return ( FALSE );
	}

#ifdef PCI_AUDIO_POLL_BEFORE_QUEUE
	if ( base->Count )
	{
		PCIAudio_Poll( base );
	}

	if ( base->Fault )
	{
		request->io_Error = IOERR_OPENFAIL;

		return ( FALSE );
	}
#endif

	if ( ( base->Ordinary ) || ( base->Count == AUDIO_MAX_QUEUED_WRITES ) || ( ( base->Count ) && ( ordinary ) ) )
	{
		request->io_Error = IOERR_UNITBUSY;

		return ( FALSE );
	}

	request->io_Offset = 0;
	request->io_Flags &= ~IOF_QUICK;
	request->io_Message.mn_Node.ln_Type = NT_MESSAGE;

	if ( ordinary )
	{
		base->Ordinary = request;
		base->Submitted = 0;

		PCIAudio_FillOrdinary( base );
	}
	else
	{
		PCIAudio_Submit( base, request, 0, request->io_Length );
	}

	base->Exec->Signal( base->Worker, PCI_AUDIO_WAKE );

	return ( TRUE );
}

// --
