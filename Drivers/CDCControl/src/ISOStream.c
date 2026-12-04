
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

static S32
FillQueue( struct CDCISOQueue *queue, U8 *records, U64 produced, U32 count, U32 stride, U32 offset )
{
	U8 *record;

	while ( ( queue->Next != produced ) && ( queue->Next - queue->Completed < CDC_ISO_QUEUE_DEPTH ) )
	{
		record = records + ( queue->Next % CDC_ISO_STREAM_DEPTH ) * stride + offset;

		if ( ( ! queue->Read ) && ( ! CDC_ISOValid( record, count, queue->Endpoint, FALSE ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}

		CDC_ISOQueueSubmit( queue, record, count, TRUE );
	}

	return ( USB2_CDC_OK );
}

// --

S32
CDC_ISOStream( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoints *endpoints )
{
	struct CDCISOStream *stream;
	struct CDCISOQueue in;
	struct CDCISOQueue out;
	struct CDCRequest *pending;

	U8 *records;
	U64 completed;
	U64 produced;
	U64 previous;
	U64 finished;
	U32 count;
	U32 in_size;
	U32 out_size;
	U32 stride;
	U32 signals;
	S32 started;
	S32 end;
	S32 result;
	S32 in_result;

	if ( CDC_CheckStop( cdc ) )
	{
		return ( USB2_CDC_NO_FUNCTION );
	}

	stream = request->Stream;
	count = request->Command.Value;
	in_size = channel->In ? count * ( 2 + endpoints->In.Stride ) : 0;
	out_size = channel->Out ? count * ( 2 + endpoints->Out.Stride ) : 0;
	stride = in_size + out_size;
	started = FALSE;
	completed = 0;
	result = USB2_CDC_OK;
	signals = ( channel->In ? channel->In->MsgPortBit : 0 ) | ( channel->Out ? channel->Out->MsgPortBit : 0 ) |
		cdc->Registration->Stack_MsgPortBit | ( 1UL << cdc->Commands->mp_SigBit ) | SIGBREAKF_CTRL_C;

	CDC_ISOQueueInit( &in, channel->In, &endpoints->In, TRUE );

	CDC_ISOQueueInit( &out, channel->Out, &endpoints->Out, FALSE );

	IExec->ObtainSemaphore( &stream->Lock );

	stream->Worker = IExec->FindTask( NULL );

	stream->WorkerBit = 1UL << cdc->Commands->mp_SigBit;
	stream->InSize = in_size;
	stream->OutSize = out_size;

	if ( request->Command.Request == USB2_CDC_STREAM_ATM_FRAMED_IN )
	{
		stream->ATMCapacity = endpoints->In.Capacity;
		stream->ATMFormat = cdc->ATMFormat;

		stream->ATMLimit = cdc->ATMFormat == 1 ? CDC_ATM_CELL_SIZE : CDC_ATMLimit( cdc );
	}

	IExec->Signal( stream->Client, stream->ClientBit );

	IExec->ReleaseSemaphore( &stream->Lock );

	while ( ! CDC_CheckStop( cdc ) )
	{
		IExec->ObtainSemaphore( &stream->Lock );

		records = stream->Records;
		produced = stream->Produced;
		end = stream->End;
		result = stream->Error;

		IExec->ReleaseSemaphore( &stream->Lock );

		if ( ( result ) || ( ( end ) && ( completed == produced ) ) )
		{
			break;
		}

		if ( ( started ) && ( completed == produced ) )
		{
			result = USB2_CDC_STREAM_GAP;

			break;
		}

		if ( ( produced == CDC_ISO_STREAM_DEPTH ) || ( end ) )
		{
			started = TRUE;
		}

		if ( started )
		{
			if ( channel->Out )
			{
				result = FillQueue( &out, records, produced, count, stride, 0 );
			}

			if ( ( ! result ) && ( channel->In ) )
			{
				result = FillQueue( &in, records, produced, count, stride, out_size );

				if ( ( cdc->Info.SubClass == 0x07 ) && ( in.Next ) )
				{
					channel->ATMISORaw = TRUE;
				}
			}

			if ( result )
			{
				break;
			}

			previous = in.Completed + out.Completed;

			result = CDC_ISOQueueComplete( &out );

			in_result = CDC_ISOQueueComplete( &in );

			if ( ! result )
			{
				result = in_result;
			}

			finished = channel->In ? in.Completed : out.Completed;

			if ( channel->Out )
			{
				finished = MIN( finished, out.Completed );
			}

			if ( completed != finished )
			{
				completed = finished;

				IExec->ObtainSemaphore( &stream->Lock );

				stream->Completed = completed;

				IExec->Signal( stream->Client, stream->ClientBit );

				IExec->ReleaseSemaphore( &stream->Lock );
			}

			if ( result )
			{
				break;
			}

			if ( previous != in.Completed + out.Completed )
			{
				continue;
			}
		}

		pending = (PTR) IExec->GetMsg( cdc->Commands );

		if ( pending )
		{
			pending->Result = USB2_CDC_BUSY;

			IExec->ReplyMsg( &pending->Message );

			continue;
		}

		if ( IExec->Wait( signals ) & SIGBREAKF_CTRL_C )
		{
			cdc->Stopped = TRUE;
		}
	}

	IExec->ObtainSemaphore( &stream->Lock );

	stream->Worker = NULL;

	IExec->ReleaseSemaphore( &stream->Lock );

	CDC_ISOQueueAbort( &out );

	CDC_ISOQueueAbort( &in );

	CDC_ISOQueueDrain( &in );

	CDC_ISOQueueDrain( &out );

	return ( CDC_CheckStop( cdc ) ? USB2_CDC_NO_FUNCTION : result );
}

// --
