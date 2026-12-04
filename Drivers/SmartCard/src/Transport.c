
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"
#include <dos/dos.h>

// --

void
SmartCard_Notice( struct SmartCardReader *reader, U32 signals )
{
	struct USB2_NotifyMessage *notice;

	if ( signals & SIGBREAKF_CTRL_C )
	{
		reader->Stopped = TRUE;
	}

	while(( notice = (PTR) IExec->GetMsg( reader->Registration->Stack_MsgPort ) ))
	{
		if ( notice->nm_Command == USBNC_Detached )
		{
			reader->Stopped = TRUE;
		}

		IExec->ReplyMsg( (PTR) notice );
	}

	if ( ! reader->Stopped )
	{
		SmartCard_PollEvents( reader );
	}
}

// --

U32
SmartCard_Now( struct SmartCardReader *reader )
{
	struct TimeVal now;

	reader->Clock->GetUpTime( &now );

	return ( now.Seconds * 1000000U + now.Microseconds );
}

// --

void
SmartCard_ClearTiming( struct SmartCardReader *reader, U8 slot )
{
	reader->WaitUS[slot] = 0;
	reader->ActiveClock[slot] = 0;
	reader->TimingType[slot] = 0;
}

// --

U32
SmartCard_WaitTime( struct SmartCardReader *reader, U8 slot, U8 protocol, const U8 *parameters )
{
	static const U16 f_values[16] = { 372, 372, 558, 744, 1116, 1488, 1860, 0,
		0, 512, 768, 1024, 1536, 2048, 0, 0 };
	static const U8 d_values[16] = { 0, 1, 2, 4, 8, 16, 32, 64, 12, 20, 0, 0, 0, 0, 0, 0 };

	uint64_t clocks;
	U32 khz;
	U32 f;
	U32 d;
	U32 bwi;

	khz = reader->ActiveClock[slot] ? reader->ActiveClock[slot] : reader->Capabilities.DefaultClockKHz;
	f = f_values[parameters[0] >> 4];
	d = d_values[parameters[0] & 15];

	if ( ( ! khz ) || ( ! f ) || ( ! d ) )
	{
		return ( 0 );
	}

	if ( protocol )
	{
		bwi = parameters[3] >> 4;

		if ( bwi > 9 )
		{
			return ( 0 );
		}

		clocks = ( 11U * f + d - 1 ) / d + ( 960U * 372U << bwi );
	}
	else
	{
		clocks = 960U * parameters[3] * f;
	}

	// Default clock is conservative when the reader adjusts its clock upward.
	return ( MIN( ( clocks * 1000U + khz - 1 ) / khz, CCID_COMMAND_US ) );
}

// --

BOOL
SmartCard_SessionLost( struct SmartCardReader *reader )
{
	return ( ( reader->Active ) && ( reader->Active->Session ) &&
		( reader->Active->Session != reader->SlotSession[reader->Active->Slot] ) );
}

// --

static BOOL
Interrupted( struct SmartCardReader *reader )
{
	return ( ( ! reader->Recovering ) && ( reader->Active ) &&
		( ( reader->Active->Cancelled ) || ( SmartCard_SessionLost( reader ) ) ) );
}

// --

S32
SmartCard_Transfer( struct SmartCardReader *reader, struct USB2_EPResource *endpoint,
	U16 operation, U8 *buffer, U32 length, U32 start, U32 budget, U32 timeout, U32 *actual )
{
	struct USB2_IORequest *request;

	U32 elapsed;
	U32 signals;
	U32 mask;

	*actual = 0;
	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	SmartCard_Notice( reader, signals );

	if ( reader->Stopped )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( Interrupted( reader ) )
	{
		return ( IOERR_ABORTED );
	}

	elapsed = SmartCard_Now( reader ) - start;

	if ( elapsed >= budget )
	{
		return ( USB2Err_Host_Timeout );
	}

	request = endpoint->IORequests[0];
	request->io_Command = operation;
	request->io_Data = buffer;
	request->io_Length = length;
	request->io_Actual = 0;
	request->io_TimeOut = ( timeout < budget - elapsed ) ? timeout : budget - elapsed;
	mask = endpoint->MsgPortBit | reader->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	if ( ( reader->Active ) && ( reader->Active->Session ) )
	{
		mask |= 1UL << reader->Commands->mp_SigBit;
	}

	if ( reader->Events )
	{
		mask |= reader->Events->MsgPortBit;
	}

	if ( ( ! reader->Recovering ) && ( endpoint == reader->Out ) && ( operation == CMD_WRITE ) )
	{
		reader->CommandSent = TRUE;
		reader->WirePending = TRUE;
		reader->WireSlot = buffer[5];
		reader->ActiveSequence = buffer[6];
	}

	IExec->SendIO( (PTR) request );

	while( ! IExec->CheckIO( (PTR) request ) )
	{
		signals = IExec->Wait( mask );

		SmartCard_Notice( reader, signals );

		// Let submitted bulk commands finish writing so recovery can drain a reply.
		if ( ( reader->Stopped ) ||
			( ( endpoint != reader->Out ) && ( Interrupted( reader ) ) ) )
		{
			if ( ! IExec->CheckIO( (PTR) request ) )
			{
				IExec->AbortIO( (PTR) request );
			}

			break;
		}
	}

	IExec->WaitIO( (PTR) request );

	*actual = request->io_Actual;

	if ( ( reader->Stopped ) || ( request->io_Error == USB2Err_Device_Detached ) )
	{
		reader->Stopped = TRUE;

		return ( USB2Err_Device_Detached );
	}

	return ( request->io_Error );
}

// --
