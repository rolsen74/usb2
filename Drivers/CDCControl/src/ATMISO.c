
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

S32
CDC_ATMFeed( struct CDCATMFramer *framer, const U8 *packet, U32 length, U32 capacity, U32 *offset )
{
	U32 count;
	U32 size;
	S32 short_packet;

	if ( length == USB2_ISO_PACKET_ERROR )
	{
		framer->Sync = FALSE;
		framer->Size = 0;

		return ( FALSE );
	}

	short_packet = length < capacity;

	if ( ! framer->Sync )
	{
		// After a scheduling gap, a short packet ends the incomplete segment.
		framer->Sync = short_packet;
		*offset = length;

		return ( FALSE );
	}

	count = length - *offset;

	if ( framer->Format == 1 )
	{
		count = MIN( count, CDC_ATM_CELL_SIZE - framer->Size );
	}

	if ( count > framer->Limit - framer->Size )
	{
		framer->Sync = short_packet;
		framer->Size = 0;
		*offset = length;

		return ( FALSE );
	}

	if ( count )
	{
		IExec->CopyMem( packet + *offset, framer->Record + framer->Size, count );

		*offset += count;
		framer->Size += count;
	}

	size = framer->Size;

	if ( framer->Format == 1 )
	{
		if ( size == CDC_ATM_CELL_SIZE )
		{
			return ( TRUE );
		}
	}
	else if ( ( short_packet ) && ( CDC_ATMValidFrame( framer->Format, framer->Limit, framer->Record, size ) ) )
	{
		return ( TRUE );
	}

	if ( short_packet )
	{
		framer->Size = 0;
	}

	return ( FALSE );
}

// --

S32
CDC_SendATMISO( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoint *endpoint )
{
	struct CDCRequest intervals;

	U8 *record;
	U32 slots;
	U32 index;
	U32 offset;
	U32 length;
	S32 result;

	if ( ! endpoint->SinglePacket )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	slots = request->Length / endpoint->Capacity + 1;

	if ( ! CDC_ISOValid( NULL, slots, endpoint, TRUE ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	intervals.Command = request->Command;
	intervals.Command.Operation = USB2_CDC_ISO_SEND;
	intervals.Command.Value = slots;
	intervals.Length = slots * ( 2 + endpoint->Stride );

	record = IExec->AllocVecTags( intervals.Length, TAG_END );

	if ( ! record )
	{
		return ( USB2_CDC_NO_MEMORY );
	}

	intervals.Data = record;
	offset = 0;

	for ( index = 0; index < slots; index++ )
	{
		length = MIN( endpoint->Capacity, request->Length - offset );
		record[2 * index] = length;
		record[2 * index + 1] = length >> 8;

		if ( length )
		{
			IExec->CopyMem( request->Data + offset, record + 2 * slots + index * endpoint->Stride, length );
		}

		offset += length;
	}

	result = CDC_ISOData( channel->Out, &intervals, endpoint );

	IExec->FreeVec( record );

	if ( result )
	{
		CDC_Idle( cdc );
	}
	else
	{
		request->Actual = request->Length;
	}

	return ( result );
}

// --

S32
CDC_ReadATMISO( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoint *endpoint )
{
	struct CDCRequest intervals;
	struct CDCATMFramer *framer;

	U8 *record;
	U32 limit;
	U32 slots;
	U32 minimum;
	U32 index;
	U32 length;
	S32 result;
	S32 error;
	S32 polled;

	if ( ! endpoint->SinglePacket )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( channel->ATMISORaw )
	{
		// The raw reader owns framing until the channel is reset.
		return ( USB2_CDC_BUSY );
	}

	limit = cdc->ATMFormat == 1 ? CDC_ATM_CELL_SIZE : CDC_ATMLimit( cdc );
	framer = &channel->ATMFramer;
	// Reserve a synchronization interval before the longest complete segment.
	minimum = limit / endpoint->Capacity + 2;
	slots = MIN( MAX( 32U, 2 * ( minimum - 1 ) ), USB2_CDC_MAX_ISO_PACKETS );
	slots = MIN( slots, USB2_CDC_MAX_TRANSFER / ( 2 + endpoint->Stride ) );
	slots = MIN( slots, 1 + ( CDC_ISO_MAX_WAIT - CDC_TIMEOUT ) / endpoint->Period );

	if ( minimum > slots )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( ! channel->ATMRecord )
	{
		channel->ATMRecord = IExec->AllocVecTags( limit, TAG_END );

		if ( ! channel->ATMRecord )
		{
			return ( USB2_CDC_NO_MEMORY );
		}
	}

	if ( ! channel->ATMISORecord )
	{
		channel->ATMISORecord = IExec->AllocVecTags( slots * ( 2 + endpoint->Stride ), TAG_END );

		if ( ! channel->ATMISORecord )
		{
			return ( USB2_CDC_NO_MEMORY );
		}
	}

	record = channel->ATMISORecord;
	polled = FALSE;
	framer->Record = channel->ATMRecord;
	framer->Limit = limit;
	framer->Format = cdc->ATMFormat;

	while ( ! channel->ATMReady )
	{
		if ( channel->ReadOffset == channel->ReadSize )
		{
			framer->Sync = FALSE;
			framer->Size = 0;

			if ( polled )
			{
				return ( USB2_CDC_IO_ERROR );
			}

			intervals.Command = request->Command;
			intervals.Command.Operation = USB2_CDC_ISO_RECEIVE;
			intervals.Command.Value = slots;
			intervals.Data = record;
			intervals.Length = slots * ( 2 + endpoint->Stride );

			result = CDC_ISOData( channel->In, &intervals, endpoint );

			error = channel->In->IORequests[0]->io_Error;

			if ( ( result ) && ( slots > minimum ) &&
				( ( error == USB2Err_Host_NoBandWidth ) || ( error == USB2Err_Stack_InvalidStructure ) ) )
			{
				intervals.Command.Value = minimum;
				intervals.Length = minimum * ( 2 + endpoint->Stride );

				result = CDC_ISOData( channel->In, &intervals, endpoint );
			}

			if ( result )
			{
				error = channel->In->IORequests[0]->io_Error;

				if ( ( error == USB2Err_Host_NoBandWidth ) || ( error == USB2Err_Stack_InvalidStructure ) )
				{
					if ( ! channel->ReadSize )
					{
						IExec->FreeVec( channel->ATMISORecord );

						channel->ATMISORecord = NULL;
					}

					return ( USB2_CDC_UNSUPPORTED );
				}

				return ( result );
			}

			channel->ReadOffset = 0;
			channel->ReadSize = intervals.Command.Value;
			polled = TRUE;
		}

		index = channel->ReadOffset;
		length = record[2 * index] | ( (U32) record[2 * index + 1] << 8 );

		channel->ATMReady = CDC_ATMFeed( framer, record + 2 * channel->ReadSize + index * endpoint->Stride,
			length, endpoint->Capacity, &channel->ATMISOOffset );

		if ( ( length == USB2_ISO_PACKET_ERROR ) || ( channel->ATMISOOffset == length ) )
		{
			channel->ReadOffset++;
			channel->ATMISOOffset = 0;
		}
	}

	request->Actual = framer->Size;

	if ( request->Length < framer->Size )
	{
		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( framer->Record, request->Data, framer->Size );

	framer->Size = 0;
	channel->ATMReady = FALSE;

	return ( USB2_CDC_OK );
}

// --
