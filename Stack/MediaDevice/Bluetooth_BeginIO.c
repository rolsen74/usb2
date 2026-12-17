
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaBluetooth.h"

// --

static SEC_CODE void
CopyResult ( struct USB2MediaDevice * base, struct IOStdReq * request, const void * value, U32 length )
{
	if ( ( ! request->io_Data ) || ( request->io_Length < length ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		return;
	}

	base->IExec->CopyMem ( value, request->io_Data, length );

	request->io_Actual = length;
}

// --

static SEC_CODE void
FormatCommand ( struct MediaBluetooth * stream, struct IOStdReq * request )
{
	struct AudioEndpoint	 endpoint;
	struct AudioPlaybackInfo info;
	struct USB2MediaDevice * base;

	U32 value;

	base = stream->Base;

	switch ( request->io_Command )
	{
		case CMD_RESET:
		{
			if ( stream->Count )
			{
				request->io_Error = IOERR_UNITBUSY;
			}
			else
			{
				MediaBluetooth_Stop ( stream );
			}

			break;
		}

		case AUDIO_CMD_QUERY_ENDPOINT:
		case AUDIO_CMD_QUERY:
		case AUDIO_CMD_GET_PLAYBACK_INFO:
		{
			MediaBluetooth_Endpoint ( base, &stream->Route, &endpoint, TRUE );

			if ( request->io_Command == AUDIO_CMD_QUERY_ENDPOINT )
			{
				CopyResult ( base, request, &endpoint, sizeof ( endpoint ) );

				break;
			}

			info.Format			   = endpoint.DefaultFormat;
			info.Format.SampleRate = stream->Rate;
			info.IntervalUS		   = MEDIA_BT_BATCH_US;
			info.PacketsPerWrite   = 1;
			info.MaxQueuedWrites   = AUDIO_MAX_QUEUED_WRITES;

			if ( request->io_Command == AUDIO_CMD_QUERY )
			{
				CopyResult ( base, request, &info.Format, sizeof ( info.Format ) );
			}
			else
			{
				CopyResult ( base, request, &info, sizeof ( info ) );
			}

			break;
		}

		case AUDIO_CMD_CHECK_RATE:
		case AUDIO_CMD_SET_RATE:
		case AUDIO_CMD_SET_ENCODING:
		{
			if ( ( ! request->io_Data ) || ( request->io_Length < sizeof ( value ) ) )
			{
				request->io_Error = IOERR_BADLENGTH;

				break;
			}

			base->IExec->CopyMem ( request->io_Data, &value, sizeof ( value ) );

			if ( request->io_Command == AUDIO_CMD_SET_ENCODING )
			{
				if ( value != AUDIO_ENCODING_PCM_S16LE )
				{
					request->io_Error = IOERR_NOCMD;

					break;
				}

				value = request->io_Offset ? request->io_Offset : stream->Rate;
			}

			if ( ( value != MEDIA_BT_RATE ) && ( value != MEDIA_BT_RATE_ALT ) )
			{
				request->io_Error = AUDIO_ERR_RATE_SETUP;

				break;
			}

			if ( ( request->io_Command != AUDIO_CMD_CHECK_RATE ) && ( value != stream->Rate ) )
			{
				if ( stream->Count )
				{
					request->io_Error = IOERR_UNITBUSY;

					break;
				}

				stream->Rate = value;

				MediaBluetooth_Stop ( stream );
			}

			request->io_Actual = sizeof ( value );
			break;
		}

		default:
		{
			request->io_Error = IOERR_NOCMD;
			break;
		}
	}
}

// --

SEC_CODE void
MediaBluetooth_BeginIO ( struct USB2MediaDevice * base, struct IOStdReq * request )
{
	struct MediaBluetooth * stream;

	BOOL queued;

	request->io_Actual = 0;
	request->io_Error  = 0;
	queued			   = FALSE;

	base->IExec->ObtainSemaphore ( &base->Lock );

	stream = base->Bluetooth;

	if ( ( ! stream ) || ( stream->Closing ) )
	{
		request->io_Error = IOERR_OPENFAIL;
	}
	else if ( ( request->io_Command == CMD_WRITE ) || ( request->io_Command == AUDIO_CMD_QUEUE_WRITE ) )
	{
		queued = MediaBluetooth_Queue ( stream, request );
	}
	else
	{
		FormatCommand ( stream, request );
	}

	if ( ( ! queued ) && ( ! ( request->io_Flags & IOF_QUICK ) ) )
	{
		base->IExec->ReplyMsg ( (PTR)request );
	}

	base->IExec->ReleaseSemaphore ( &base->Lock );
}

// --
