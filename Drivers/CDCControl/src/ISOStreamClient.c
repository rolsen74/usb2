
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

static S32
ConsumeATM( struct CDCISOStream *stream, struct CDCATMFramer *framer, const U8 *record, U32 size, U32 count )
{
	const U8 *packet;
	U32 stride;
	U32 index;
	U32 length;
	U32 offset;

	stride = size / count - 2;

	for ( index = 0; index < count; index++ )
	{
		packet = record + 2 * count + index * stride;
		length = record[2 * index] | ( (U32) record[2 * index + 1] << 8 );
		offset = 0;

		do
		{
			if ( CDC_ATMFeed( framer, packet, length, stream->ATMCapacity, &offset ) )
			{
				if ( IExec->SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C )
				{
					return ( USB2_CDC_CANCELLED );
				}

				if ( ! stream->Callbacks.Consume( stream->Callbacks.UserData, framer->Record, framer->Size ) )
				{
					return ( USB2_CDC_IO_ERROR );
				}

				framer->Size = 0;
			}
		}
		while ( ( length != USB2_ISO_PACKET_ERROR ) && ( offset < length ) );
	}

	return ( USB2_CDC_OK );
}

// --

void
CDC_ISOStreamClient( struct CDCRequest *request )
{
	struct CDCISOStream *stream;
	struct CDCATMFramer framer;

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
	S32 accepted;

	stream = request->Stream;
	records = NULL;
	produced = 0;
	consumed = 0;
	end = FALSE;
	error = USB2_CDC_OK;
	done = FALSE;
	framer.Record = NULL;
	framer.Size = 0;
	framer.Sync = FALSE;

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

			accepted = TRUE;

			if ( request->Command.Request == USB2_CDC_STREAM_ATM_FRAMED_IN )
			{
				if ( ! framer.Record )
				{
					framer.Limit = stream->ATMLimit;
					framer.Format = stream->ATMFormat;

					framer.Record = IExec->AllocVecTags( framer.Limit, TAG_END );
				}

				if ( ! framer.Record )
				{
					error = USB2_CDC_NO_MEMORY;

					Publish( stream, records, produced, end, error );

					continue;
				}

				error = ConsumeATM( stream, &framer, record, in_size, request->Command.Value );
				accepted = ! error;
			}
			else if ( in_size )
			{
				accepted = stream->Callbacks.Consume( stream->Callbacks.UserData, record, in_size );
			}

			if ( accepted )
			{
				consumed++;
			}
			else
			{
				if ( ! error )
				{
					error = USB2_CDC_IO_ERROR;
				}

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

	IExec->FreeVec( framer.Record );
}

// --
