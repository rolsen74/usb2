
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaBluetooth.h"
#include <devices/usb2pcm.h>

// --

// All queue operations run under the media device lock.
SEC_CODE void
MediaBluetooth_Reply ( struct MediaBluetooth * stream, U32 index, S8 error )
{
	struct IOStdReq *				request;
	static const struct AudioFormat format = { .Encoding = AUDIO_ENCODING_PCM_S16LE, .Channels = 2 };

	U32 peak;

	request = stream->Writes[index].Request;

	while ( index + 1 < stream->Count )
	{
		stream->Writes[index] = stream->Writes[index + 1];
		index++;
	}

	stream->Count--;
	request->io_Error = error;

	if ( ( ! error ) && ( request->io_Actual ) )
	{
		peak = AudioPCM_Peak ( &format, request->io_Data, request->io_Actual );

		stream->Base->USB->usb_IUSB2->USB2_Attr_Set ( 0, USB2Tag_Attr_AudioPlaybackPeak, &peak, sizeof ( peak ) );
	}

	stream->Base->IExec->ReplyMsg ( (PTR)request );
}

// --

SEC_CODE void
MediaBluetooth_AbortIO ( struct USB2MediaDevice * base, struct IOStdReq * request )
{
	struct MediaBluetooth * stream;

	U32 index;

	base->IExec->ObtainSemaphore ( &base->Lock );

	stream = base->Bluetooth;

	if ( stream )
	{
		for ( index = 0; index < stream->Count; index++ )
		{
			if ( stream->Writes[index].Request == request )
			{
				MediaBluetooth_Stop ( stream );

				break;
			}
		}
	}

	base->IExec->ReleaseSemaphore ( &base->Lock );
}

// --

SEC_CODE BOOL
MediaBluetooth_Queue ( struct MediaBluetooth * stream, struct IOStdReq * request )
{
	if ( ( ! request->io_Data ) || ( ! request->io_Length ) || ( request->io_Length % MEDIA_BT_FRAME_BYTES ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		return ( FALSE );
	}

	if ( ( stream->AbortingWrites ) || ( stream->Count == AUDIO_MAX_QUEUED_WRITES )
		 || ( ( stream->Count ) && ( request->io_Command == CMD_WRITE ) ) )
	{
		request->io_Error = IOERR_UNITBUSY;

		return ( FALSE );
	}

	request->io_Offset = 0;
	request->io_Flags &= ~IOF_QUICK;
	request->io_Message.mn_Node.ln_Type	   = NT_MESSAGE;
	stream->Writes[stream->Count].Request  = request;
	stream->Writes[stream->Count].Copied   = 0;
	stream->Writes[stream->Count].EndFrame = 0;
	stream->Count++;

	if ( stream->Worker )
	{
		stream->Base->IExec->Signal ( stream->Worker, MEDIA_BT_WAKE );
	}

	return ( TRUE );
}

// --
