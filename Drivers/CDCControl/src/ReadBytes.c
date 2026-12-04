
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

static S32
WaitFramedRead( struct CDCInterface *cdc, struct CDCChannel *channel, struct USB2_IORequest *io, struct CDCRequest *request, S32 *submitted )
{
	U32 signals;
	S32 cancelled;
	S32 error;

	IExec->ObtainSemaphore( &request->CancelLock );

	request->ReadWorker = IExec->FindTask( NULL );

	request->ReadWorkerBit = 1UL << cdc->Commands->mp_SigBit;
	cancelled = request->Cancelled;

	IExec->ReleaseSemaphore( &request->CancelLock );

	*submitted = ! cancelled;

	if ( ! cancelled )
	{
		signals = request->ReadWorkerBit | channel->In->MsgPortBit |
			cdc->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

		IExec->SendIO( (PTR) io );

		while ( ( ! cancelled ) && ( ! CDC_CheckStop( cdc ) ) && ( ! IExec->CheckIO( (PTR) io ) ) )
		{
			if ( IExec->Wait( signals ) & SIGBREAKF_CTRL_C )
			{
				cdc->Stopped = TRUE;
			}

			IExec->ObtainSemaphore( &request->CancelLock );

			cancelled = request->Cancelled;

			IExec->ReleaseSemaphore( &request->CancelLock );
		}

		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			IExec->AbortIO( (PTR) io );
		}

		error = IExec->WaitIO( (PTR) io );
	}
	else
	{
		io->io_Actual = 0;
		error = IOERR_ABORTED;
	}

	IExec->ObtainSemaphore( &request->CancelLock );

	request->ReadWorker = NULL;

	IExec->ReleaseSemaphore( &request->CancelLock );

	return ( error );
}

// --

S32
CDC_ReadBytes( struct CDCInterface *cdc, struct CDCChannel *channel, U8 *data, U32 length, S32 *reset, S32 wait, struct CDCRequest *cancel )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 *buffer;
	U32 actual;
	U32 count;
	S32 error;
	S32 empty;
	S32 submitted;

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

			submitted = TRUE;

			if ( cancel )
			{
				error = WaitFramedRead( cdc, channel, io, cancel, &submitted );
			}
			else
			{
				error = CDC_WaitCAPIRead( cdc, channel, io );
			}

			if ( error == USB2Err_Host_Stall )
			{
				cdc->USB->USB2_EPRes_Destall( resource );
			}

			if ( ( error ) || ( io->io_Actual > resource->BufferSize ) )
			{
				// Failed transfers can consume bytes without reporting them.
				*reset = ( actual ) || ( io->io_Actual ) || ( ( submitted ) &&
					( ( ( cdc->Info.SubClass != 0x0b ) && ( cdc->Info.SubClass != 4 ) ) ||
					  ( error != USB2Err_Host_Timeout ) ) );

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
