
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static void
WriteTable( const struct devUnit *unit, const struct IONode *node, const U16 *offsets, U8 *ndp, U32 size )
{
	U32 index;
	U32 entry;

	memset( ndp, 0, size );

	memcpy( ndp, unit->unit_NCMFormat32 ? "ncm0" : "NCM0", 4 );

	CDC_Put16( ndp + 4, size );

	for( index = 0; index < node->TxCount; index++ )
	{
		if ( unit->unit_NCMFormat32 )
		{
			entry = 16 + 8 * index;

			CDC_Put32( ndp + entry, offsets[index] );

			CDC_Put32( ndp + entry + 4, node->TxFrames[index].Length );
		}
		else
		{
			entry = 8 + 4 * index;

			CDC_Put16( ndp + entry, offsets[index] );

			CDC_Put16( ndp + entry + 2, node->TxFrames[index].Length );
		}
	}
}

// --

S32
NCM_SendBatch( struct devUnit *unit, struct IONode *node )
{
	struct IOSana2Req *request;

	U16 offsets[WIRED_MAX_TX_FRAMES];
	U8 *buffer;
	U32 size;
	U32 nth;
	U32 first;
	U32 previous;
	U32 table;
	U32 used;
	U32 end;
	U32 limit;
	U32 alignment;
	U32 base;
	U32 entry;
	U32 frame;
	U32 length;
	U32 wire;
	U32 index;
	U32 header;
	U32 start;
	U16 command;
	S32 extended;

	request = (PTR) IExec->GetHead( &unit->unit_TxList );

	if ( ( ! request ) || ( ! IExec->GetSucc( (PTR) request ) ) )
	{
		return ( FALSE );
	}

	buffer = node->Buffer;
	extended = unit->unit_NCMExtended;
	nth = extended ? NCM_NTHX_SIZE : unit->unit_NCMFormat32 ? NCM_NTH32_SIZE : NCM_NTH16_SIZE;
	limit = MIN( unit->unit_NCMOutMax, node->BufferSize );
	alignment = unit->unit_NCMTxAlignment - 1;
	base = unit->unit_NCMFormat32 ? 16 : 8;
	entry = unit->unit_NCMFormat32 ? 8 : 4;
	first = 0;
	previous = 0;
	used = nth;

	for( index = 0; ( index < WIRED_MAX_TX_FRAMES ) && ( node->TxCount < unit->unit_NCMTxDatagrams ); index++ )
	{
		request = (PTR) IExec->GetHead( &unit->unit_TxList );

		if ( ! request )
		{
			break;
		}

		command = request->ios2_Req.io_Command;

		if ( command == USB2_ETH_CMD_NCM_TX_SEGMENT )
		{
			break;
		}

		length = TXFrameSize( request );

		table = 0;
		wire = length;
		size = base + entry * ( node->TxCount + 2 );

		if ( extended )
		{
			table = ( used + alignment ) & ~alignment;

			start = table + NCM_NDPX_SIZE + 1;
			wire = MAX( length, 60 ) + ( ( unit->unit_NCMTxFCS || NCM_TX_CHECKSUM_COMMAND( command ) ) ? 0 : 4 );
		}
		else
		{
			start = used;
		}

		// The raw header is only available after the caller's copy hook.
		frame = NCM_WorstFrameOffset( unit->unit_NCMTxDivisor, unit->unit_NCMTxRemainder, start, NCM_MAX_ETH_HEADER );

		end = extended ? frame + wire : ( ( frame + wire + alignment ) & ~alignment ) + size;

		if ( ( length ) && ( end > limit ) )
		{
			break;
		}

		request = (PTR) IExec->RemHead( &unit->unit_TxList );

		if ( ! PrepareTXFrame( unit, request, length ? buffer + start : NULL,
			length ? limit - start : 0, &node->TxFrames[node->TxCount] ) )
		{
			ReplySanaRequest( unit, request );

			continue;
		}

		header = NCM_TxEthernetHeader( buffer + start, length );

		if ( ( extended ) && ( NCM_InsertTxVLAN( unit, buffer + start, command ) ) )
		{
			header -= NCM_VLAN_SIZE;
		}

		frame = NCM_FrameOffset( unit->unit_NCMTxDivisor, unit->unit_NCMTxRemainder, start, header );

		memmove( buffer + frame, buffer + start, length );

		memset( buffer + used, 0, frame - used );

		if ( extended )
		{
			wire = NCM_WriteExtendedDatagram( unit, buffer + table, buffer + frame, length, command, 0 );

			if ( previous )
			{
				CDC_Put32( buffer + previous + 4, table - previous );
			}
			else
			{
				first = table;
			}

			previous = table;
		}

		offsets[node->TxCount++] = frame;
		used = frame + wire;
	}

	if ( ! node->TxCount )
	{
		return ( FALSE );
	}

	if ( ! extended )
	{
		first = ( used + alignment ) & ~alignment;
		size = base + entry * ( node->TxCount + 1 );

		memset( buffer + used, 0, first - used );

		WriteTable( unit, node, offsets, buffer + first, size );

		used = first + size;
	}

	memcpy( buffer, extended ? "ncmx" : unit->unit_NCMFormat32 ? "ncmh" : "NCMH", 4 );

	CDC_Put16( buffer + 4, nth );

	CDC_Put16( buffer + 6, unit->unit_NCMSequence++ );

	if ( ( extended ) || ( unit->unit_NCMFormat32 ) )
	{
		CDC_Put32( buffer + 8, used );

		CDC_Put32( buffer + 12, first );
	}
	else
	{
		CDC_Put16( buffer + 8, used );

		CDC_Put16( buffer + 10, first );
	}

	SubmitTX( unit, node, used );

	return ( TRUE );
}

// --
