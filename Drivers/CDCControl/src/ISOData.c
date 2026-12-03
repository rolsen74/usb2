
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

// Keep synchronous batches bounded while allowing intervals longer than CDC_TIMEOUT.
#define CDC_ISO_MAX_WAIT 30000000U

// --

static U32
ReadLength( const U8 *record, U32 index )
{
	return ( record[2 * index] | ( (U32) record[2 * index + 1] << 8 ) );
}

// --

S32
CDC_ISOValid( const struct CDCRequest *request, const struct CDCISDNEndpoint *endpoint )
{
	U32 count;
	U32 index;
	U32 length;

	count = request->Command.Value;

	if ( ( ! count ) || ( count > USB2_CDC_MAX_ISO_PACKETS ) ||
		( request->Length != count * ( 2 + endpoint->Stride ) ) ||
		( count - 1 > ( CDC_ISO_MAX_WAIT - CDC_TIMEOUT ) / endpoint->Period ) )
	{
		return ( FALSE );
	}

	if ( request->Command.Operation == USB2_CDC_ISO_SEND )
	{
		for( index = 0; index < count; index++ )
		{
			length = ReadLength( request->Data, index );

			if ( ( ! length ) || ( length > endpoint->Capacity ) )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

S32
CDC_ISOData( struct USB2_EPResource *resource, struct CDCRequest *request, const struct CDCISDNEndpoint *endpoint )
{
	struct USB2_IORequest *io;

	U16 lengths[USB2_CDC_MAX_ISO_PACKETS];
	U8 *slots;
	U8 *record;
	U32 payload;
	U32 count;
	U32 index;
	U32 byte;
	U32 length;
	S32 read;
	S32 error;

	count = request->Command.Value;
	record = request->Data;
	read = request->Command.Operation == USB2_CDC_ISO_RECEIVE;
	payload = 0;

	slots = record + 2 * count;

	for( index = 0; index < count; index++ )
	{
		lengths[index] = USB2_ISO_PACKET_ERROR;

		if ( ! read )
		{
			length = ReadLength( record, index );

			lengths[index] = length;
			payload += length;
		}
	}

	io = resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = slots;
	io->io_Length = count * endpoint->Stride;
	io->io_Offset = 0;
	io->io_TimeOut = CDC_TIMEOUT + ( count - 1 ) * endpoint->Period;
	io->io_AllowShortPackets = read;
	io->io_IsoPacketLengths = lengths;
	io->io_IsoPacketCount = count;

	error = IExec->DoIO( (PTR) io );

	io->io_Data = NULL;
	io->io_IsoPacketLengths = NULL;
	io->io_IsoPacketCount = 0;

	if ( ( error ) || ( ( ! read ) && ( io->io_Actual != payload ) ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	if ( read )
	{
		for( index = 0; index < count; index++ )
		{
			length = lengths[index];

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
			length = lengths[index];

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

	request->Actual = request->Length;

	return ( USB2_CDC_OK );
}

// --
