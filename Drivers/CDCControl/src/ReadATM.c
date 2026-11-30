
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

static S32
ReadBulk( struct CDCInterface *cdc, struct USB2_EPResource *resource, U8 *data, U32 size, S32 packet )
{
	struct USB2_IORequest *io;

	S32 error;

	if ( CDC_CheckStop( cdc ) )
	{
		return ( USB2Err_Device_Detached );
	}

	io = resource->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = size;
	io->io_TimeOut = CDC_TIMEOUT;
	io->io_AllowShortPackets = TRUE;

	error = IExec->DoIO( (PTR) io );

	io->io_Data = NULL;

	// UHCI can report a completed single packet when it races the timer.
	if ( ( error ) && ( ( ! packet ) || ( error != USB2Err_Host_Timeout ) || ( ! io->io_Actual ) ) )
	{
		return ( error );
	}

	return ( io->io_Actual <= size ? (S32) io->io_Actual : USB2Err_Host_Overflow );
}

// --

static S32
ReadFailure( struct CDCInterface *cdc )
{
	// Returning the data interface to alternate zero drops unsynchronized data.
	CDC_Idle( cdc );

	return ( USB2_CDC_IO_ERROR );
}

// --

static S32
ReadCells( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request )
{
	struct USB2_EPResource *resource;

	U8 *packet;
	U32 copied;
	U32 count;
	U32 limit;
	S32 actual;
	S32 empty;

	if ( request->Length < CDC_ATM_CELL_SIZE )
	{
		request->Actual = CDC_ATM_CELL_SIZE;

		return ( USB2_CDC_SHORT_BUFFER );
	}

	resource = channel->In;
	packet = resource->Buffers[0];
	copied = 0;
	limit = request->Length / CDC_ATM_CELL_SIZE * CDC_ATM_CELL_SIZE;
	empty = FALSE;

	while ( copied < limit )
	{
		if ( channel->ReadOffset == channel->ReadSize )
		{
			if ( channel->ATMShort )
			{
				channel->ATMShort = FALSE;

				if ( channel->ATMSize )
				{
					channel->ATMSize = 0;

					return ( USB2_CDC_IO_ERROR );
				}

				if ( copied )
				{
					break;
				}
			}

			actual = ReadBulk( cdc, resource, packet, resource->EndPointMax, TRUE );

			if ( actual < 0 )
			{
				if ( actual == USB2Err_Host_Timeout )
				{
					if ( copied )
					{
						break;
					}

					return ( USB2_CDC_IO_ERROR );
				}

				return ( ReadFailure( cdc ) );
			}

			channel->ReadOffset = 0;
			channel->ReadSize = actual;
			channel->ATMShort = (U32) actual < resource->EndPointMax;

			if ( ! actual )
			{
				if ( empty )
				{
					return ( USB2_CDC_IO_ERROR );
				}

				empty = TRUE;
				continue;
			}

			empty = FALSE;
		}

		count = MIN( CDC_ATM_CELL_SIZE - channel->ATMSize, channel->ReadSize - channel->ReadOffset );

		IExec->CopyMem( packet + channel->ReadOffset, channel->ATMCell + channel->ATMSize, count );

		channel->ReadOffset += count;
		channel->ATMSize += count;

		if ( channel->ATMSize == CDC_ATM_CELL_SIZE )
		{
			IExec->CopyMem( channel->ATMCell, request->Data + copied, CDC_ATM_CELL_SIZE );

			copied += CDC_ATM_CELL_SIZE;
			channel->ATMSize = 0;
		}
	}

	request->Actual = copied;

	return ( USB2_CDC_OK );
}

// --

static S32
ReadSegment( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request )
{
	struct USB2_EPResource *resource;

	U32 limit;
	U32 packet;
	U32 size;
	S32 actual;

	resource = channel->In;

	limit = CDC_ATMLimit( cdc );
	packet = resource->EndPointMax;
	size = limit + packet;

	if ( ! channel->ATMRecord )
	{
		channel->ATMRecord = IExec->AllocVecTags( size, TAG_END );

		if ( ! channel->ATMRecord )
		{
			return ( USB2_CDC_NO_MEMORY );
		}
	}

	if ( ! channel->ATMReady )
	{
		// Wait for one packet so a quiet link can time out without resetting the alternate.
		actual = ReadBulk( cdc, resource, channel->ATMRecord, packet, TRUE );

		if ( actual == USB2Err_Host_Timeout )
		{
			return ( USB2_CDC_IO_ERROR );
		}

		if ( actual < 0 )
		{
			return ( ReadFailure( cdc ) );
		}

		if ( (U32) actual == packet )
		{
			if ( packet > limit )
			{
				return ( ReadFailure( cdc ) );
			}

			// Leave room for the ZLP after an exact-length segment.
			actual = ReadBulk( cdc, resource, channel->ATMRecord + packet, limit, FALSE );

			if ( ( actual < 0 ) || ( (U32) actual == limit ) )
			{
				return ( ReadFailure( cdc ) );
			}

			actual += packet;
		}

		if ( ! CDC_ATMValidData( cdc, channel->ATMRecord, actual ) )
		{
			return ( USB2_CDC_IO_ERROR );
		}

		channel->ATMSize = actual;
		channel->ATMReady = TRUE;
	}

	request->Actual = channel->ATMSize;

	if ( request->Length < channel->ATMSize )
	{
		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( channel->ATMRecord, request->Data, channel->ATMSize );

	channel->ATMSize = 0;
	channel->ATMReady = FALSE;

	return ( USB2_CDC_OK );
}

// --

S32
CDC_ReadATM( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request )
{
	if ( cdc->ATMFormat == 1 )
	{
		return ( ReadCells( cdc, channel, request ) );
	}

	return ( ReadSegment( cdc, channel, request ) );
}

// --
