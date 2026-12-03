
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

static U32
ReadLength( const U8 *record, U32 index )
{
	return ( record[2 * index] | ( (U32) record[2 * index + 1] << 8 ) );
}

// --

S32
CDC_ISOValid( const U8 *record, U32 count, const struct CDCISDNEndpoint *endpoint, S32 read )
{
	U32 index;
	U32 length;

	if ( ( ! count ) || ( count > USB2_CDC_MAX_ISO_PACKETS ) ||
		( count - 1 > ( CDC_ISO_MAX_WAIT - CDC_TIMEOUT ) / endpoint->Period ) )
	{
		return ( FALSE );
	}

	if ( ! read )
	{
		for( index = 0; index < count; index++ )
		{
			length = ReadLength( record, index );

			if ( length > endpoint->Capacity )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

void
CDC_ISOPrepare( struct CDCISOTransfer *transfer, struct USB2_IORequest *io, U8 *record,
	U32 count, const struct CDCISDNEndpoint *endpoint, S32 read )
{
	U32 index;
	U32 length;

	transfer->IO = io;
	transfer->Record = record;
	transfer->Payload = 0;

	for( index = 0; index < count; index++ )
	{
		transfer->Lengths[index] = USB2_ISO_PACKET_ERROR;

		if ( ! read )
		{
			length = ReadLength( record, index );

			transfer->Lengths[index] = length;
			transfer->Payload += length;
		}
	}

	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = record + 2 * count;
	io->io_Length = count * endpoint->Stride;
	io->io_Offset = 0;
	io->io_TimeOut = CDC_TIMEOUT + ( count - 1 ) * endpoint->Period;
	io->io_AllowShortPackets = read;
	io->io_IsoFlags = 0;
	io->io_IsoPacketLengths = transfer->Lengths;
	io->io_IsoPacketCount = count;
}

// --

S32
CDC_ISOComplete( struct CDCISOTransfer *transfer, const struct CDCISDNEndpoint *endpoint, S32 error )
{
	struct USB2_IORequest *io;

	U8 *slots;
	U8 *record;
	U32 count;
	U32 payload;
	U32 index;
	U32 byte;
	U32 length;
	S32 read;

	io = transfer->IO;
	record = transfer->Record;
	payload = transfer->Payload;
	count = io->io_IsoPacketCount;
	read = io->io_Command == CMD_READ;
	slots = record + 2 * count;

	transfer->IO = NULL;
	io->io_Data = NULL;
	io->io_IsoPacketLengths = NULL;
	io->io_IsoPacketCount = 0;
	io->io_IsoFlags = 0;

	if ( error == USB2Err_Host_IsoDiscontinuity )
	{
		return ( USB2_CDC_STREAM_GAP );
	}

	if ( ( error ) || ( ( ! read ) && ( io->io_Actual != payload ) ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	if ( ! read )
	{
		for ( index = 0; index < count; index++ )
		{
			if ( transfer->Lengths[index] == USB2_ISO_PACKET_ERROR )
			{
				return ( USB2_CDC_IO_ERROR );
			}
		}
	}

	if ( read )
	{
		for( index = 0; index < count; index++ )
		{
			length = transfer->Lengths[index];

			if ( length == USB2_ISO_PACKET_ERROR )
			{
				continue;
			}

			if ( length > endpoint->Capacity )
			{
				return ( USB2_CDC_IO_ERROR );
			}

			payload += length;
		}

		if ( payload != io->io_Actual )
		{
			return ( USB2_CDC_IO_ERROR );
		}

		for( index = 0; index < count; index++ )
		{
			length = transfer->Lengths[index];

			// Clear all bytes outside the interval's actual payload before publishing its slot.
			byte = length == USB2_ISO_PACKET_ERROR ? 0 : length;

			for( ; byte < endpoint->Stride; byte++ )
			{
				slots[index * endpoint->Stride + byte] = 0;
			}

			record[2 * index] = length;
			record[2 * index + 1] = length >> 8;
		}
	}

	return ( USB2_CDC_OK );
}

// --

S32
CDC_ISOData( struct USB2_EPResource *resource, struct CDCRequest *request, const struct CDCISDNEndpoint *endpoint )
{
	struct CDCISOTransfer transfer;

	S32 result;
	S32 error;

	CDC_ISOPrepare( &transfer, resource->IORequests[0], request->Data, request->Command.Value,
		endpoint, request->Command.Operation == USB2_CDC_ISO_RECEIVE );

	error = IExec->DoIO( (PTR) transfer.IO );

	result = CDC_ISOComplete( &transfer, endpoint, error );

	if ( ! result )
	{
		request->Actual = request->Length;
	}

	return ( result );
}

// --
