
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
ReadBytes( struct CDCInterface *cdc, struct CDCChannel *channel, U8 *data, U32 length, S32 *reset )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 *buffer;
	U32 actual;
	U32 count;
	S32 error;
	S32 empty;

	resource = channel->In;
	io = resource->IORequests[0];
	buffer = resource->Buffers[0];
	actual = 0;
	empty = FALSE;

	while ( actual < length )
	{
		if ( channel->ReadOffset == channel->ReadSize )
		{
			io->io_Command = CMD_READ;
			io->io_Data = buffer;
			io->io_Length = resource->BufferSize;
			io->io_TimeOut = CDC_TIMEOUT;
			io->io_AllowShortPackets = TRUE;

			error = IExec->DoIO( (PTR) io );

			if ( error == USB2Err_Host_Stall )
			{
				cdc->USB->USB2_EPRes_Destall( resource );
			}

			if ( ( error ) || ( io->io_Actual > resource->BufferSize ) )
			{
				// Failed transfers can consume bytes without reporting them.
				*reset = TRUE;

				return ( FALSE );
			}

			if ( ! io->io_Actual )
			{
				if ( empty )
				{
					*reset = actual != 0;

					return ( FALSE );
				}

				empty = TRUE;
				continue;
			}

			empty = FALSE;
			channel->ReadOffset = 0;
			channel->ReadSize = io->io_Actual;
		}

		count = MIN( length - actual, channel->ReadSize - channel->ReadOffset );

		IExec->CopyMem( buffer + channel->ReadOffset, data + actual, count );

		channel->ReadOffset += count;
		actual += count;
	}

	return ( TRUE );
}

// --

S32
CDC_ReadOBEX( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request )
{
	U32 size;
	S32 reset;

	if ( ! channel->OBEXSize )
	{
		if ( ! ReadBytes( cdc, channel, channel->OBEXHeader, sizeof( channel->OBEXHeader ), &reset ) )
		{
			if ( reset )
			{
				CDC_Idle( cdc );
			}

			return ( USB2_CDC_IO_ERROR );
		}

		size = ( (U32) channel->OBEXHeader[1] << 8 ) | channel->OBEXHeader[2];

		if ( size < sizeof( channel->OBEXHeader ) )
		{
			CDC_Idle( cdc );

			return ( USB2_CDC_IO_ERROR );
		}

		channel->OBEXSize = size;
	}

	size = channel->OBEXSize;

	if ( request->Length < size )
	{
		request->Actual = size;

		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( channel->OBEXHeader, request->Data, sizeof( channel->OBEXHeader ) );

	if ( ! ReadBytes( cdc, channel, request->Data + sizeof( channel->OBEXHeader ),
		size - sizeof( channel->OBEXHeader ), &reset ) )
	{
		CDC_Idle( cdc );

		return ( USB2_CDC_IO_ERROR );
	}

	channel->OBEXSize = 0;
	request->Actual = size;

	return ( USB2_CDC_OK );
}

// --
