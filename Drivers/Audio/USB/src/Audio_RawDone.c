
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Audio_RawDone( struct AudioUnit *unit )
{
	struct IOStdReq *client;
	struct USB2_IORequest *ioreq;
	struct AudioUSBPackets *packets;

	U32 index;
	U32 total;
	U32 stride;
	U32 feedback;
	U16 length;
	S32 capture;
	S32 error;

	ioreq = (PTR) GetMsg( unit->Stream->MsgPort );

	if ( ! ioreq )
	{
		return;
	}

	client = unit->RawActive;

	if ( ! client )
	{
		return;
	}

	packets = &unit->RawPackets;
	capture = ioreq->io_Command == CMD_READ;
	stride = unit->PacketBytes;
	error = ioreq->io_Error;
	total = 0;

	if ( ! error )
	{
		for( index = 0; index < packets->Count; index++ )
		{
			length = unit->RawLengths[index];

			if ( length == USB2_ISO_PACKET_ERROR )
			{
				continue;
			}

			if ( length > unit->Format.PacketBytes )
			{
				error = IOERR_BADLENGTH;

				break;
			}

			total += length;
		}

		if ( total != ioreq->io_Actual )
		{
			error = IOERR_BADLENGTH;
		}
	}

	ObtainSemaphore( &unit->Base->Semaphore );

	if ( client->io_Flags & AUDIO_IO_ABORT )
	{
		error = IOERR_ABORTED;
	}

	if ( ! error )
	{
		for( index = 0; index < packets->Count; index++ )
		{
			length = unit->RawLengths[index];
			packets->Lengths[index] = length;

			if ( ( capture ) && ( length ) && ( length != USB2_ISO_PACKET_ERROR ) )
			{
				CopyMem( (U8 *) ioreq->io_Data + stride * index, (U8 *) packets->Data + stride * index, length );
			}
		}
	}

	unit->RawActive = NULL;
	client->io_Error = error;
	client->io_Actual = error ? 0 : total;

	ReplyMsg( (PTR) client );

	ReleaseSemaphore( &unit->Base->Semaphore );

	feedback = unit->FeedbackRate;

	Audio_Feedback_Stop( unit );

	unit->FeedbackRate = feedback;
}

// --
