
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

S32
CDC_ISODuplex( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoints *endpoints )
{
	struct CDCISOQueue in;
	struct CDCISOQueue out;

	U32 index;
	U32 count;
	U32 batches;
	U32 signals;
	U64 completed;
	U32 in_size;
	U32 out_size;
	U8 *in_records;

	if ( CDC_CheckStop( cdc ) )
	{
		return ( USB2_CDC_NO_FUNCTION );
	}

	count = request->Command.Value;
	batches = request->Command.Request;
	signals = channel->In->MsgPortBit | channel->Out->MsgPortBit |
		cdc->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	out_size = count * ( 2 + endpoints->Out.Stride );
	in_size = count * ( 2 + endpoints->In.Stride );
	in_records = request->Data + out_size * batches;

	CDC_ISOQueueInit( &out, channel->Out, &endpoints->Out, FALSE );

	CDC_ISOQueueInit( &in, channel->In, &endpoints->In, TRUE );

	if ( cdc->Info.SubClass == 0x07 )
	{
		channel->ATMISORaw = TRUE;
	}

	for ( index = 0; ( index < batches ) && ( index < CDC_ISO_QUEUE_DEPTH ); index++ )
	{
		CDC_ISOQueueSubmit( &in, in_records + in.Next * in_size, count, FALSE );

		CDC_ISOQueueSubmit( &out, request->Data + out.Next * out_size, count, FALSE );
	}

	while ( ! CDC_CheckStop( cdc ) )
	{
		if ( ( in.Completed == batches ) && ( out.Completed == batches ) )
		{
			request->Actual = request->Length;

			return ( USB2_CDC_OK );
		}

		completed = in.Completed + out.Completed;

		if ( ( CDC_ISOQueueComplete( &in ) ) || ( CDC_ISOQueueComplete( &out ) ) || ( CDC_CheckStop( cdc ) ) )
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
					CDC_ISOQueueSubmit( &in, in_records + in.Next * in_size, count, FALSE );
				}

				if ( ( out.Next < batches ) && ( ! out.Slots[out.Next % CDC_ISO_QUEUE_DEPTH].IO ) )
				{
					CDC_ISOQueueSubmit( &out, request->Data + out.Next * out_size, count, FALSE );
				}
			}
		}
	}

	CDC_ISOQueueAbort( &out );

	CDC_ISOQueueAbort( &in );

	CDC_ISOQueueDrain( &in );

	CDC_ISOQueueDrain( &out );

	return ( CDC_CheckStop( cdc ) ? USB2_CDC_NO_FUNCTION : USB2_CDC_IO_ERROR );
}

// --
