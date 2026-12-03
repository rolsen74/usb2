
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

void
CDC_ISOQueueInit( struct CDCISOQueue *queue, struct USB2_EPResource *resource,
	const struct CDCISDNEndpoint *endpoint, S32 read )
{
	U32 index;

	queue->Resource = resource;
	queue->Endpoint = endpoint;
	queue->Next = 0;
	queue->Completed = 0;
	queue->Read = read;

	for ( index = 0; index < CDC_ISO_QUEUE_DEPTH; index++ )
	{
		queue->Slots[index].IO = NULL;
	}
}

// --

void
CDC_ISOQueueSubmit( struct CDCISOQueue *queue, U8 *record, U32 count, S32 continuous )
{
	struct CDCISOTransfer *transfer;

	U32 index;

	index = queue->Next % CDC_ISO_QUEUE_DEPTH;
	transfer = &queue->Slots[index];

	CDC_ISOPrepare( transfer, queue->Resource->IORequests[index], record, count, queue->Endpoint, queue->Read );

	if ( queue->Next != queue->Completed )
	{
		// The controller can activate the next request while its predecessor is still on the bus.
		transfer->IO->io_TimeOut += count * queue->Endpoint->Period;
	}

	if ( continuous )
	{
		transfer->IO->io_IsoFlags = queue->Next ? USB2_ISO_CONTINUE : USB2_ISO_STREAM_START;
	}

	queue->Next++;

	IExec->SendIO( (PTR) transfer->IO );
}

// --

S32
CDC_ISOQueueComplete( struct CDCISOQueue *queue )
{
	struct CDCISOTransfer *transfer;

	S32 error;
	S32 result;

	while ( queue->Completed != queue->Next )
	{
		transfer = &queue->Slots[queue->Completed % CDC_ISO_QUEUE_DEPTH];

		if ( ! IExec->CheckIO( (PTR) transfer->IO ) )
		{
			break;
		}

		error = IExec->WaitIO( (PTR) transfer->IO );

		result = CDC_ISOComplete( transfer, queue->Endpoint, error );

		if ( error == USB2Err_Device_Detached )
		{
			return ( USB2_CDC_NO_FUNCTION );
		}

		if ( result )
		{
			return ( result );
		}

		queue->Completed++;
	}

	return ( USB2_CDC_OK );
}

// --

void
CDC_ISOQueueAbort( struct CDCISOQueue *queue )
{
	struct USB2_IORequest *io;

	U32 index;

	// Cancel queued work before aborting the request that currently owns the endpoint.
	for ( index = 0; ( index < queue->Next ) && ( index < CDC_ISO_QUEUE_DEPTH ); index++ )
	{
		io = queue->Slots[( queue->Next - 1 - index ) % CDC_ISO_QUEUE_DEPTH].IO;

		if ( ( io ) && ( ! IExec->CheckIO( (PTR) io ) ) )
		{
			IExec->AbortIO( (PTR) io );
		}
	}
}

// --

void
CDC_ISOQueueDrain( struct CDCISOQueue *queue )
{
	struct CDCISOTransfer *transfer;

	U32 index;

	for ( index = 0; index < CDC_ISO_QUEUE_DEPTH; index++ )
	{
		transfer = &queue->Slots[index];

		if ( transfer->IO )
		{
			IExec->WaitIO( (PTR) transfer->IO );

			CDC_ISOComplete( transfer, queue->Endpoint, IOERR_ABORTED );
		}
	}
}

// --
