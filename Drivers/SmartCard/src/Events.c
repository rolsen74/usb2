
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"

// --

static void
StartRead( struct SmartCardReader *reader )
{
	struct USB2_IORequest *request;

	request = reader->Events->IORequests[0];
	request->io_Command = CMD_READ;
	request->io_Data = reader->Events->Buffers[0];
	request->io_Length = reader->Events->EndPointMax;
	request->io_Actual = 0;
	request->io_TimeOut = 0;
	reader->EventActive = TRUE;

	IExec->SendIO( (PTR) request );
}

// --

void
SmartCard_OpenEvents( struct SmartCardReader *reader )
{
	U32 length;

	length = 1 + ( reader->Info.Slots + 3 ) / 4;
	reader->EventResult = USB2SC_Unsupported;

	if ( ! reader->InterruptIn )
	{
		return;
	}

	reader->EventResult = USB2SC_USBError;

	reader->Events = reader->USB->USB2_EPRes_ObtainTags( reader->Registration,
		USB2Tag_EPRes_InterfaceNr, (U32) reader->Interface,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
		USB2Tag_EPRes_EndPointNr, (U32) reader->InterruptIn,
		USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_AllowShortPackets, TRUE,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize,
		TAG_END );

	if ( ! reader->Events )
	{
		return;
	}

	if ( ( ! reader->Events->IORequests ) || ( ! reader->Events->IORequests[0] ) ||
		( ! reader->Events->Buffers ) || ( ! reader->Events->Buffers[0] ) ||
		( ! reader->Events->MsgPortBit ) || ( reader->Events->EndPointMax < length ) ||
		( reader->Events->BufferSize < reader->Events->EndPointMax ) )
	{
		SmartCard_CloseEvents( reader );

		return;
	}

	reader->EventResult = USB2SC_Okay;

	StartRead( reader );
}

// --

static struct USB2SmartCardEvent *
NextEvent( struct SmartCardReader *reader )
{
	U32 index;

	index = reader->EventNext++ % CCID_EVENT_HISTORY;

	if ( reader->EventCount < CCID_EVENT_HISTORY )
	{
		reader->EventCount++;
	}

	return ( &reader->EventHistory[index] );
}

// --

static void
PublishEvent( struct SmartCardReader *reader, U32 length )
{
	struct USB2SmartCardEvent *event;

	const U8 *data;
	U32 bytes;
	U32 used;
	U32 slot;

	bytes = ( reader->Info.Slots + 3 ) / 4;
	used = ( reader->Info.Slots % 4 ) * 2;
	data = reader->Events->Buffers[0];

	if ( ( length == 4 ) && ( data[0] == 0x51 ) && ( data[1] < reader->Info.Slots ) )
	{
		reader->WaitUS[data[1]] = 0;

		IExec->DebugPrintF( "USB2 CCID: hardware error %02lx on slot %lu sequence %lu\n",
			(U32) data[3], (U32) data[1], (U32) data[2] );

		return;
	}

	if ( ( length != 1 + bytes ) || ( data[0] != 0x50 ) || ( ( used ) && ( data[bytes] >> used ) ) )
	{
		return;
	}

	for ( slot = 0; slot < reader->Info.Slots; slot++ )
	{
		if ( data[1 + slot / 4] & ( 2U << ( 2 * ( slot % 4 ) ) ) )
		{
			reader->WaitUS[slot] = 0;
		}
	}

	IExec->ObtainSemaphore( &reader->Base->Lock );

	event = NextEvent( reader );
	event->Slots = reader->Info.Slots;

	IExec->CopyMem( data + 1, event->SlotBits, bytes );

	IExec->ReleaseSemaphore( &reader->Base->Lock );
}

// --

void
SmartCard_PollEvents( struct SmartCardReader *reader )
{
	struct USB2_IORequest *request;
	struct USB2SmartCardEvent *event;

	U32 slot;

	if ( ! reader->EventActive )
	{
		return;
	}

	request = reader->Events->IORequests[0];

	if ( ! IExec->CheckIO( (PTR) request ) )
	{
		return;
	}

	IExec->WaitIO( (PTR) request );

	reader->EventActive = FALSE;

	if ( request->io_Error )
	{
		if ( ( request->io_Error != USB2Err_Device_Detached ) && ( ! reader->EventErrors ) )
		{
			for ( slot = 0; slot < reader->Info.Slots; slot++ )
			{
				reader->WaitUS[slot] = 0;
			}

			IExec->ObtainSemaphore( &reader->Base->Lock );

			event = NextEvent( reader );
			event->Slots = 0;

			IExec->ReleaseSemaphore( &reader->Base->Lock );
		}

		if ( ( request->io_Error != USB2Err_Device_Detached ) && ( ++reader->EventErrors <= 3 ) &&
			( ( request->io_Error != USB2Err_Host_Stall ) || ( reader->USB->USB2_EPRes_Destall( reader->Events ) ) ) )
		{
			StartRead( reader );

			return;
		}

		IExec->ObtainSemaphore( &reader->Base->Lock );

		reader->EventResult = request->io_Error == USB2Err_Device_Detached ? USB2SC_NoReader : USB2SC_USBError;

		IExec->ReleaseSemaphore( &reader->Base->Lock );

		if ( request->io_Error == USB2Err_Device_Detached )
		{
			reader->Stopped = TRUE;
		}

		return;
	}

	reader->EventErrors = 0;

	PublishEvent( reader, request->io_Actual );

	StartRead( reader );
}

// --

void
SmartCard_CloseEvents( struct SmartCardReader *reader )
{
	struct USB2_IORequest *request;

	if ( ! reader->Events )
	{
		return;
	}

	if ( reader->EventActive )
	{
		request = reader->Events->IORequests[0];

		if ( ! IExec->CheckIO( (PTR) request ) )
		{
			IExec->AbortIO( (PTR) request );
		}

		IExec->WaitIO( (PTR) request );

		reader->EventActive = FALSE;
	}

	reader->USB->USB2_EPRes_Release( reader->Events );

	reader->Events = NULL;
}

// --
