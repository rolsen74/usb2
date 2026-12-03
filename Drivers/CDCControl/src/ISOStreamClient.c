
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include <dos/dos.h>

// --

static void
Publish( struct CDCISOStream *stream, U8 *records, U64 produced, S32 end, S32 error )
{
	IExec->ObtainSemaphore( &stream->Lock );

	stream->Records = records;
	stream->Produced = produced;
	stream->End = end;
	stream->Error = error;

	if ( stream->Worker )
	{
		IExec->Signal( stream->Worker, stream->WorkerBit );
	}

	IExec->ReleaseSemaphore( &stream->Lock );
}

// --

void
CDC_ISOStreamClient( struct CDCRequest *request )
{
	struct CDCISOStream *stream;

	U8 *records;
	U8 *record;
	U64 produced;
	U64 consumed;
	U64 completed;
	U32 in_size;
	U32 out_size;
	U32 stride;
	S32 end;
	S32 error;
	S32 done;
	S32 ready;
	S32 decision;

	stream = request->Stream;
	records = NULL;
	produced = 0;
	consumed = 0;
	end = FALSE;
	error = USB2_CDC_OK;
	done = FALSE;

	for ( ;; )
	{
		if ( ! done )
		{
			done = IExec->GetMsg( request->Message.mn_ReplyPort ) != NULL;
		}

		if ( ( ! done ) && ( IExec->SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) )
		{
			error = USB2_CDC_CANCELLED;

			Publish( stream, records, produced, end, error );
		}

		IExec->ObtainSemaphore( &stream->Lock );

		completed = stream->Completed;
		in_size = stream->InSize;
		out_size = stream->OutSize;
		ready = stream->Worker != NULL;

		IExec->ReleaseSemaphore( &stream->Lock );

		stride = in_size + out_size;

		if ( ( ! error ) && ( consumed != completed ) )
		{
			record = records + ( consumed % CDC_ISO_STREAM_DEPTH ) * stride + out_size;

			if ( ( ! in_size ) || ( stream->Callbacks.Consume( stream->Callbacks.UserData, record, in_size ) ) )
			{
				consumed++;
			}
			else
			{
				error = USB2_CDC_IO_ERROR;

				Publish( stream, records, produced, end, error );
			}

			continue;
		}

		if ( done )
		{
			break;
		}

		if ( ( ! error ) && ( ! end ) && ( ready ) && ( produced - consumed < CDC_ISO_STREAM_DEPTH ) )
		{
			if ( ! records )
			{
				records = IExec->AllocVecTags( stride * CDC_ISO_STREAM_DEPTH, TAG_END );
			}

			if ( ! records )
			{
				error = USB2_CDC_NO_MEMORY;
			}
			else
			{
				record = records + ( produced % CDC_ISO_STREAM_DEPTH ) * stride;

				decision = stream->Callbacks.Produce( stream->Callbacks.UserData, out_size ? record : NULL, out_size );

				switch ( decision )
				{
					case USB2_CDC_STREAM_BATCH: produced++; break;
					case USB2_CDC_STREAM_END: end = TRUE; break;
					default: error = USB2_CDC_IO_ERROR; break;
				}
			}

			Publish( stream, records, produced, end, error );

			continue;
		}

		if ( IExec->Wait( stream->ClientBit | SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C )
		{
			error = USB2_CDC_CANCELLED;

			Publish( stream, records, produced, end, error );
		}
	}

	request->Actual = MIN( consumed, 0xffffffffU );

	if ( ! request->Result )
	{
		request->Result = error;
	}

	if ( records )
	{
		IExec->FreeVec( records );
	}
}

// --
