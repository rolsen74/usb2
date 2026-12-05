
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/UWB.h"

// --

static U32
EventSize( const U8 *data, U32 remaining )
{
	// General RCEB lengths from WUSB 1.0 §8.6. A negative size is
	// the fixed part of a record ending in a little-endian length field.
	static const S8 sizes[] =
	{
		[0] = -8, [1] = -11, [2] = 6, [3] = -6, [4] = 5, [5] = -8,
		[6] = 4, [7] = -6, [8] = -9, [9] = 9, [10] = -16, [11] = -8,
		[16] = 5, [17] = 11, [18] = -6, [19] = 5, [20] = 5, [21] = 5,
		[22] = 7, [23] = 7, [24] = 5, [25] = 5, [26] = 5, [27] = 5,
		[28] = 5, [29] = 5, [30] = 5, [31] = 5
	};

	// WHCI 0.96 extended type 1, DAA energy and filter confirmations.
	static const U8 extended[] = { [0] = 24, [32] = 7, [33] = 7 };

	S32 entry;
	U32 length;

	if ( ( remaining < 4 ) || ( data[3] == 255 ) )
	{
		return ( 0 );
	}

	if ( ( ! data[0] ) && ( data[1] == 255 ) && ( data[2] == 255 ) )
	{
		return ( 4 );
	}

	if ( ( data[0] == 1 ) && ( ! data[2] ) && ( data[1] < sizeof( extended ) ) && ( extended[data[1]] ) )
	{
		entry = extended[data[1]];
	}
	else if ( ( ! data[0] ) && ( ! data[2] ) && ( data[1] < sizeof( sizes ) ) && ( sizes[data[1]] ) )
	{
		entry = sizes[data[1]];
	}
	else
	{
		// Vendor and newer unframed records can be passed as a terminal record.
		return ( remaining );
	}

	length = entry < 0 ? -entry : entry;

	if ( length > remaining )
	{
		return ( 0 );
	}

	if ( entry < 0 )
	{
		length += data[length - 2] | ( (U32) data[length - 1] << 8 );
	}

	return ( length <= remaining ? length : 0 );
}

// --

static void
Capture( struct UWBController *controller, const U8 *data, U32 length )
{
	struct UWBEvent *event;

	IExec->ObtainSemaphore( &controller->Base->Lock );

	if ( length )
	{
		if ( controller->EventCount == UWB_EVENT_COUNT )
		{
			controller->EventHead = ( controller->EventHead + 1 ) % UWB_EVENT_COUNT;
			controller->EventCount--;
			controller->EventLoss = TRUE;
		}

		event = &controller->History[( controller->EventHead + controller->EventCount ) % UWB_EVENT_COUNT];

		IExec->CopyMem( data, event->Data, length );

		event->Length = length;
		controller->EventCount++;
	}
	else
	{
		controller->EventLoss = TRUE;
	}

	IExec->ReleaseSemaphore( &controller->Base->Lock );
}

// --

void
UWB_RecoverEvents( struct UWBController *controller )
{
	if ( controller->EventStall )
	{
		if ( controller->USB->USB2_EPRes_Destall( controller->Events ) )
		{
			controller->EventStall = FALSE;
		}
		else
		{
			controller->EventRetry = TRUE;

			if ( ++controller->EventErrors > 3 )
			{
				controller->Stopped = TRUE;
			}
		}
	}

	if ( controller->EventRetry )
	{
		controller->ClockRequest->Request.io_Command = TR_ADDREQUEST;
		controller->ClockRequest->Time.Seconds = 0;
		controller->ClockRequest->Time.Microseconds = UWB_RETRY_US;

		IExec->DoIO( &controller->ClockRequest->Request );

		controller->EventRetry = FALSE;
	}
}

// --

void
UWB_StartEvents( struct UWBController *controller )
{
	struct USB2_IORequest *io;

	if ( ( controller->Stopped ) || ( controller->EventPending ) || ( controller->EventRetry ) || ( controller->EventStall ) )
	{
		return;
	}

	io = controller->Events->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = controller->Events->Buffers[0];
	io->io_Length = MIN( controller->Events->BufferSize, UWB_EVENT_BUFFER_SIZE );
	io->io_TimeOut = 0;
	controller->EventPending = TRUE;

	IExec->SendIO( (PTR) io );
}

// --

void
UWB_StopEvents( struct UWBController *controller )
{
	struct USB2_IORequest *io;

	if ( ! controller->EventPending )
	{
		return;
	}

	io = controller->Events->IORequests[0];

	if ( ! IExec->CheckIO( (PTR) io ) )
	{
		IExec->AbortIO( (PTR) io );
	}

	IExec->WaitIO( (PTR) io );

	controller->EventPending = FALSE;
}

// --

void
UWB_PollEvents( struct UWBController *controller, const U8 *match, struct UWBRequest *command )
{
	struct USB2_IORequest *io;

	const U8 *data;
	U32 remaining;
	U32 length;

	io = controller->Events->IORequests[0];

	if ( ( ! controller->EventPending ) || ( ! IExec->CheckIO( (PTR) io ) ) )
	{
		return;
	}

	IExec->WaitIO( (PTR) io );

	controller->EventPending = FALSE;

	if ( io->io_Error )
	{
		if ( io->io_Error == USB2Err_Host_Timeout )
		{
			return;
		}

		Capture( controller, NULL, 0 );

		if ( command )
		{
			command->Result = USB2_UWB_IO_ERROR;
		}

		if ( io->io_Error == USB2Err_Device_Nak )
		{
			controller->EventRetry = TRUE;
		}
		else if ( ( io->io_Error == USB2Err_Device_Detached ) || ( ++controller->EventErrors > 3 ) )
		{
			controller->Stopped = TRUE;
		}
		else if ( io->io_Error == USB2Err_Host_Stall )
		{
			controller->EventStall = TRUE;
		}
		else
		{
			controller->EventRetry = TRUE;
		}

		return;
	}

	controller->EventErrors = 0;
	data = controller->Events->Buffers[0];
	remaining = io->io_Actual;

	if ( remaining > io->io_Length )
	{
		Capture( controller, NULL, 0 );

		return;
	}

	while ( remaining )
	{
		length = EventSize( data, remaining );

		if ( ! length )
		{
			Capture( controller, NULL, 0 );

			break;
		}

		if ( ! data[3] )
		{
			Capture( controller, data, length );
		}
		else if ( controller->RetiredContext[data[3]] )
		{
			controller->RetiredContext[data[3]] = FALSE;
		}
		else if ( ( match ) && ( ! command->Actual ) && ( data[3] == match[3] ) &&
			( ( ( data[0] == match[0] ) && ( data[1] == match[1] ) && ( data[2] == match[2] ) ) ||
			  ( ( ! data[0] ) && ( data[1] == 255 ) && ( data[2] == 255 ) ) ) )
		{
			command->Actual = length;
			command->Result = USB2_UWB_SHORT_BUFFER;

			if ( command->Capacity >= length )
			{
				IExec->CopyMem( data, command->Output, length );

				command->Result = USB2_UWB_OK;
			}
		}

		data += length;
		remaining -= length;
	}
}

// --
