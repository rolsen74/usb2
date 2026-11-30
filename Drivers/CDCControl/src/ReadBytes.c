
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
CDC_ReadBytes( struct CDCInterface *cdc, struct CDCChannel *channel, U8 *data, U32 length, S32 *reset, S32 wait )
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
			io->io_TimeOut = ( ( wait ) && ( ! actual ) ) ? 0 : CDC_TIMEOUT;
			io->io_AllowShortPackets = TRUE;

			error = cdc->Info.SubClass == 0x05 ? CDC_WaitCAPIRead( cdc, channel, io ) : IExec->DoIO( (PTR) io );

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
