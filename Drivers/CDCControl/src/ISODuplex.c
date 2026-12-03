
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

struct CDCDuplexDirection
{
	struct CDCISOTransfer Slots[ CDC_ISO_QUEUE_DEPTH ];
	struct USB2_EPResource *Resource;
	const struct CDCISDNEndpoint *Endpoint;
	U8 *Records;
	U32 RecordSize;
	U32 Next;
	U32 Completed;
	S32 Read;
};

// --

S32
CDC_ISODuplexValid( const struct CDCRequest *request, const struct CDCISDNEndpoints *endpoints )
{
	const U8 *record;
	U32 batches;
	U32 count;
	U32 combined_stride;
	U32 index;
	U32 out_size;
	U32 total;

	batches = request->Command.Request;
	count = request->Command.Value;
	total = count * batches;
	combined_stride = 4U + endpoints->In.Stride + endpoints->Out.Stride;

	if ( ( ! total ) || ( count > USB2_CDC_MAX_ISO_PACKETS ) ||
		( total > USB2_CDC_MAX_ISO_DUPLEX / combined_stride ) ||
		( request->Length != total * combined_stride ) ||
		( total - 1 > ( CDC_ISO_MAX_WAIT - CDC_TIMEOUT ) / endpoints->Out.Period ) )
	{
		return ( FALSE );
	}

	record = request->Data;
	out_size = count * ( 2 + endpoints->Out.Stride );

	for ( index = 0; index < batches; index++ )
	{
		if ( ! CDC_ISOValid( record, count, &endpoints->Out, FALSE ) )
		{
			return ( FALSE );
		}

		record += out_size;
	}

	return ( TRUE );
}

// --

static void
InitDirection( struct CDCDuplexDirection *direction, struct USB2_EPResource *resource,
	const struct CDCISDNEndpoint *endpoint, U8 *records, U32 count, S32 read )
{
	U32 index;

	direction->Resource = resource;
	direction->Endpoint = endpoint;
	direction->Records = records;
	direction->RecordSize = count * ( 2 + endpoint->Stride );
	direction->Next = 0;
	direction->Completed = 0;
	direction->Read = read;

	for ( index = 0; index < CDC_ISO_QUEUE_DEPTH; index++ )
	{
		direction->Slots[index].IO = NULL;
	}
}

// --

static void
QueueBatch( struct CDCDuplexDirection *direction, U32 count )
{
	struct CDCISOTransfer *transfer;

	U32 index;

	index = direction->Next % CDC_ISO_QUEUE_DEPTH;
	transfer = &direction->Slots[index];

	CDC_ISOPrepare( transfer, direction->Resource->IORequests[index],
		direction->Records + direction->Next * direction->RecordSize, count, direction->Endpoint, direction->Read );

	if ( direction->Next != direction->Completed )
	{
		// The controller can activate the next request while its predecessor is still on the bus.
		transfer->IO->io_TimeOut += count * direction->Endpoint->Period;
	}

	direction->Next++;

	IExec->SendIO( (PTR) transfer->IO );
}

// --

static S32
CompleteDirection( struct CDCDuplexDirection *direction )
{
	struct CDCISOTransfer *transfer;

	U32 index;
	S32 error;

	for ( index = 0; index < CDC_ISO_QUEUE_DEPTH; index++ )
	{
		transfer = &direction->Slots[index];

		if ( ( ! transfer->IO ) || ( ! IExec->CheckIO( (PTR) transfer->IO ) ) )
		{
			continue;
		}

		error = IExec->WaitIO( (PTR) transfer->IO );

		if ( CDC_ISOComplete( transfer, direction->Endpoint, error ) )
		{
			return ( FALSE );
		}

		direction->Completed++;
	}

	return ( TRUE );
}

// --

static void
AbortDirection( struct CDCDuplexDirection *direction )
{
	struct USB2_IORequest *io;

	U32 index;

	// Cancel queued work before aborting the request that currently owns the endpoint.
	for ( index = 0; ( index < direction->Next ) && ( index < CDC_ISO_QUEUE_DEPTH ); index++ )
	{
		io = direction->Slots[( direction->Next - 1 - index ) % CDC_ISO_QUEUE_DEPTH].IO;

		if ( ( io ) && ( ! IExec->CheckIO( (PTR) io ) ) )
		{
			IExec->AbortIO( (PTR) io );
		}
	}
}

// --

static void
DrainDirection( struct CDCDuplexDirection *direction )
{
	struct CDCISOTransfer *transfer;
	struct USB2_IORequest *io;

	U32 index;

	for ( index = 0; index < CDC_ISO_QUEUE_DEPTH; index++ )
	{
		transfer = &direction->Slots[index];
		io = transfer->IO;

		if ( io )
		{
			IExec->WaitIO( (PTR) io );

			CDC_ISOComplete( transfer, direction->Endpoint, IOERR_ABORTED );
		}
	}
}

// --

S32
CDC_ISODuplex( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoints *endpoints )
{
	struct CDCDuplexDirection in;
	struct CDCDuplexDirection out;

	U32 index;
	U32 count;
	U32 batches;
	U32 signals;
	U32 completed;

	if ( CDC_CheckStop( cdc ) )
	{
		return ( USB2_CDC_NO_FUNCTION );
	}

	count = request->Command.Value;
	batches = request->Command.Request;
	signals = channel->In->MsgPortBit | channel->Out->MsgPortBit |
		cdc->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	InitDirection( &out, channel->Out, &endpoints->Out, request->Data, count, FALSE );

	InitDirection( &in, channel->In, &endpoints->In, request->Data + out.RecordSize * batches, count, TRUE );

	for ( index = 0; ( index < batches ) && ( index < CDC_ISO_QUEUE_DEPTH ); index++ )
	{
		QueueBatch( &in, count );

		QueueBatch( &out, count );
	}

	while ( ! CDC_CheckStop( cdc ) )
	{
		if ( ( in.Completed == batches ) && ( out.Completed == batches ) )
		{
			request->Actual = request->Length;

			return ( USB2_CDC_OK );
		}

		completed = in.Completed + out.Completed;

		if ( ( ! CompleteDirection( &in ) ) || ( ! CompleteDirection( &out ) ) || ( CDC_CheckStop( cdc ) ) )
		{
			break;
		}

		if ( completed == in.Completed + out.Completed )
		{
			if ( IExec->Wait( signals ) & SIGBREAKF_CTRL_C )
			{
				cdc->Stopped = TRUE;
			}
		}
		else
		{
			for ( index = 0; index < CDC_ISO_QUEUE_DEPTH; index++ )
			{
				if ( ( in.Next < batches ) && ( ! in.Slots[in.Next % CDC_ISO_QUEUE_DEPTH].IO ) )
				{
					QueueBatch( &in, count );
				}

				if ( ( out.Next < batches ) && ( ! out.Slots[out.Next % CDC_ISO_QUEUE_DEPTH].IO ) )
				{
					QueueBatch( &out, count );
				}
			}
		}
	}

	AbortDirection( &out );

	AbortDirection( &in );

	DrainDirection( &in );

	DrainDirection( &out );

	return ( CDC_CheckStop( cdc ) ? USB2_CDC_NO_FUNCTION : USB2_CDC_IO_ERROR );
}

// --
