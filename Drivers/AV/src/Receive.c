
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"
#include <dos/dos.h>

// --

#define AV_POLL_USECS 20000U

// --

static void
Arm( struct AVFunction *av )
{
	av->Clock->Request.io_Command = TR_ADDREQUEST;
	av->Clock->Time.Seconds = 0;
	av->Clock->Time.Microseconds = AV_POLL_USECS;
	av->ClockPending = TRUE;

	IExec->SendIO( (PTR) av->Clock );
}

// --

S32
AV_StartClock( struct AVFunction *av )
{
	av->ClockPort = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! av->ClockPort )
	{
		return ( FALSE );
	}

	av->Clock = IExec->AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *av->Clock ),
		ASOIOR_ReplyPort, av->ClockPort, TAG_END );

	if ( ! av->Clock )
	{
		return ( FALSE );
	}

	if ( IExec->OpenDevice( TIMERNAME, UNIT_MICROHZ, (PTR) av->Clock, 0 ) )
	{
		IExec->FreeSysObject( ASOT_IOREQUEST, av->Clock );

		av->Clock = NULL;

		return ( FALSE );
	}

	Arm( av );

	return ( TRUE );
}

// --

static void
Join( struct IORequest *io )
{
	if ( ! IExec->CheckIO( io ) )
	{
		IExec->AbortIO( io );
	}

	IExec->WaitIO( io );
}

// --

void
AV_StopClock( struct AVFunction *av )
{
	if ( av->Clock )
	{
		if ( av->ClockPending )
		{
			Join( (PTR) av->Clock );
		}

		IExec->CloseDevice( (PTR) av->Clock );

		IExec->FreeSysObject( ASOT_IOREQUEST, av->Clock );
	}

	if ( av->ClockPort )
	{
		IExec->FreeSysObject( ASOT_PORT, av->ClockPort );
	}
}

// --

static void
ClearFrame( struct AVFunction *av )
{
	if ( av->Incoming )
	{
		IExec->FreeVec( av->Incoming );
	}

	av->Incoming = NULL;
	av->HeaderUsed = 0;
	av->BodyUsed = 0;
	av->BodySize = 0;
	av->BodyPadded = 0;
}

// --

void
AV_ResetReceive( struct AVFunction *av )
{
	if ( av->ReadPending )
	{
		Join( (PTR) av->In->IORequests[0] );
	}

	if ( av->NullPending )
	{
		Join( (PTR) av->Out->IORequests[0] );
	}

	av->ReadPending = FALSE;
	av->NullPending = FALSE;
	av->IdlePending = FALSE;
	av->DrainPending = FALSE;

	ClearFrame( av );
}

// --

static S32
BeginFrame( struct AVFunction *av )
{
	struct AVRequest *request;
	const struct USB2_AVCommand *command;

	U32 flags;
	U32 type;
	U32 address;
	U32 channels;

	flags = AV_Get32( av->Header );

	address = AV_Get32( av->Header + 4 );

	channels = AV_Get32( av->Header + 8 );

	type = ( flags >> 16 ) & 15;
	request = av->Exchange;

	if ( ! flags )
	{
		av->FrameKind = AV_FRAME_NULL;

		return ( ( ! address ) && ( ! channels ) && ( ! av->BodySize ) );
	}

	if ( ( flags & 0xffff ) && ( type == 4 ) )
	{
		if ( ( ! ( flags & AV_VENDOR_BIT ) ) && ( ( flags & 0xfe000000U ) ||
			( ( ( flags >> 20 ) & 15 ) != USB2_AV_CURRENT && ( ( flags >> 20 ) & 15 ) != USB2_AV_NEXT ) ) )
		{
			return ( FALSE );
		}

		av->FrameKind = AV_FRAME_NOTIFY;

		if ( av->BodySize > sizeof( av->EventSmall ) )
		{
			av->Incoming = IExec->AllocVecTags( av->BodySize, TAG_END );
		}

		return ( TRUE );
	}

	if ( ( ! request ) || ( request->Complete ) )
	{
		return ( FALSE );
	}

	command = &request->Command;

	if ( ( ( flags & 0x7fffffff ) !=
		( command->Entity | ( (U32) command->Type << 16 ) | ( (U32) command->Property << 20 ) ) ) ||
		( address != ( command->Selector | ( (U32) command->OutputChannel << 16 ) ) ) ||
		( channels != ( command->InputChannel | ( (U32) command->InputPin << 16 ) ) ) ||
		( ( av->BodySize ) && ( ( flags & 0x80000000 ) || ( type == USB2_AV_SET ) ) ) )
	{
		return ( FALSE );
	}

	av->FrameKind = AV_FRAME_RESPONSE;

	return ( TRUE );
}

// --

static void
FinishFrame( struct AVFunction *av )
{
	struct AVRequest *request;
	const U8 *data;

	if ( av->FrameKind == AV_FRAME_NOTIFY )
	{
		data = av->BodySize <= sizeof( av->EventSmall ) ? av->EventSmall : av->Incoming;

		if ( data )
		{
			AV_QueueEvent( av, av->Header, data, av->BodySize );
		}
		else
		{
			av->EventsDropped++;
		}
	}
	else if ( av->FrameKind == AV_FRAME_RESPONSE )
	{
		request = av->Exchange;
		request->Actual = av->BodySize;
		request->Result = av->Header[3] & 0x80 ? USB2_AV_REJECTED : USB2_AV_OK;

		if ( av->BodySize > request->Capacity )
		{
			request->Result = USB2_AV_SHORT_BUFFER;
		}

		request->Complete = TRUE;
	}
}

// --

static S32
Receive( struct AVFunction *av, const U8 *data, U32 size )
{
	U8 *output;
	U32 count;
	U32 payload;

	while ( size )
	{
		if ( av->HeaderUsed < AV_HEADER_SIZE )
		{
			count = MIN( size, AV_HEADER_SIZE - av->HeaderUsed );

			IExec->CopyMem( data, av->Header + av->HeaderUsed, count );

			av->HeaderUsed += count;
			data += count;
			size -= count;

			if ( av->HeaderUsed < AV_HEADER_SIZE )
			{
				break;
			}

			av->BodySize = AV_Get32( av->Header + 12 );

			if ( av->BodySize > USB2_AV_MAX_PAYLOAD )
			{
				return ( FALSE );
			}

			av->BodyPadded = ( ( AV_HEADER_SIZE + av->BodySize + AV_ALIGNMENT - 1 ) & ~( AV_ALIGNMENT - 1 ) ) - AV_HEADER_SIZE;

			if ( ! BeginFrame( av ) )
			{
				return ( FALSE );
			}
		}

		count = MIN( size, av->BodyPadded - av->BodyUsed );

		if ( av->BodyUsed < av->BodySize )
		{
			output = NULL;

			if ( av->FrameKind == AV_FRAME_NOTIFY )
			{
				output = av->BodySize <= sizeof( av->EventSmall ) ? av->EventSmall : av->Incoming;
			}
			else if ( ( av->FrameKind == AV_FRAME_RESPONSE ) && ( av->BodySize <= av->Exchange->Capacity ) )
			{
				output = av->Exchange->Output;
			}

			payload = MIN( count, av->BodySize - av->BodyUsed );

			if ( ( output ) && ( payload ) )
			{
				IExec->CopyMem( data, output + av->BodyUsed, payload );
			}
		}

		av->BodyUsed += count;
		data += count;
		size -= count;

		if ( av->BodyUsed == av->BodyPadded )
		{
			FinishFrame( av );

			ClearFrame( av );
		}
	}

	return ( TRUE );
}

// --

static void
SendNull( struct AVFunction *av )
{
	struct USB2_IORequest *io;

	U8 *data;
	U32 index;

	io = av->Out->IORequests[0];
	data = av->Out->Buffers[0];

	for ( index = 0; index < AV_ALIGNMENT; index++ )
	{
		data[index] = 0;
	}

	io->io_Command = CMD_WRITE;
	io->io_Data = data;
	io->io_Length = AV_ALIGNMENT;
	io->io_TimeOut = AV_TIMEOUT;
	io->io_AddZeroPackets = FALSE;

	av->NullPending = TRUE;

	IExec->SendIO( (PTR) io );
}

// --

U32
AV_ServiceMask( struct AVFunction *av )
{
	U32 mask;

	mask = av->Registration->Stack_MsgPortBit | ( 1UL << av->Commands->mp_SigBit ) |
		( 1UL << av->ClockPort->mp_SigBit ) | SIGBREAKF_CTRL_C;

	if ( av->In )
	{
		mask |= av->In->MsgPortBit;
	}

	if ( av->Out )
	{
		mask |= av->Out->MsgPortBit;
	}

	return ( mask );
}

// --

S32
AV_ServiceControl( struct AVFunction *av )
{
	struct USB2_IORequest *io;

	S32 tick;
	S32 error;
	S32 waiting;
	S32 probe;

	tick = IExec->CheckIO( (PTR) av->Clock ) != NULL;

	if ( tick )
	{
		IExec->WaitIO( (PTR) av->Clock );

		av->Ticks++;

		Arm( av );
	}

	if ( ! av->Active )
	{
		return ( TRUE );
	}

	io = av->Out->IORequests[0];

	if ( ( av->NullPending ) && ( IExec->CheckIO( (PTR) io ) ) )
	{
		error = IExec->WaitIO( (PTR) io );

		av->NullPending = FALSE;

		if ( ( error ) || ( io->io_Actual != AV_ALIGNMENT ) )
		{
			av->ReceiveError = USB2_AV_IO_ERROR;

			return ( FALSE );
		}
	}

	io = av->In->IORequests[0];

	if ( ( av->ReadPending ) && ( IExec->CheckIO( (PTR) io ) ) )
	{
		error = IExec->WaitIO( (PTR) io );

		av->ReadPending = FALSE;

		if ( error )
		{
			if ( ( error != USB2Err_Host_Timeout ) || ( ( ! av->ReadIdle ) && ( ! av->Writing ) ) || ( io->io_Actual ) || ( av->HeaderUsed ) )
			{
				av->ReceiveError = USB2_AV_IO_ERROR;

				return ( FALSE );
			}

			av->IdlePending = FALSE;
			av->DrainPending = FALSE;
		}
		else if ( ! io->io_Actual )
		{
			av->IdlePending = FALSE;
			av->DrainPending = av->HeaderUsed != 0;
		}
		else
		{
			if ( ( io->io_Actual > AV_BUFFER_SIZE ) || ( ! Receive( av, av->In->Buffers[0], io->io_Actual ) ) )
			{
				av->ReceiveError = USB2_AV_BAD_RESPONSE;

				return ( FALSE );
			}

			av->DrainPending = ( io->io_Actual == AV_BUFFER_SIZE ) || ( av->HeaderUsed );
		}
	}

	waiting = ( av->Exchange ) && ( ! av->Exchange->Complete );

	probe = ( tick ) && ( ! av->ReadPending ) && ( ! av->IdlePending ) && ( ! av->NullPending ) &&
		( ! av->DrainPending ) && ( ! av->Exchange ) &&
		( av->Speed != USBSPEED_Super );
	av->IdlePending |= probe;

	if ( ( ! av->ReadPending ) && ( ( waiting ) || ( av->IdlePending ) || ( av->DrainPending ) || ( av->Speed == USBSPEED_Super ) ) )
	{
		av->ReadIdle = ! waiting;
		io->io_Command = CMD_READ;
		io->io_Data = av->In->Buffers[0];
		io->io_Length = AV_BUFFER_SIZE;
		io->io_TimeOut = ( waiting || av->IdlePending || av->DrainPending ) ? AV_TIMEOUT : 0;
		av->ReadPending = TRUE;

		IExec->SendIO( (PTR) io );
	}

	if ( probe )
	{
		SendNull( av );
	}

	return ( TRUE );
}

// --
