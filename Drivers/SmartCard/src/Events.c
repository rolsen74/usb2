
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

	reader->Events = reader->USB->USB2_EPRes_ObtainTags( reader->Registration,
		USB2Tag_EPRes_InterfaceNr, (U32) reader->Interface,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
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

static void
PublishEvent( struct SmartCardReader *reader, U32 length )
{
	struct USB2SmartCardEvent *event;

	const U8 *data;
	U32 bytes;
	U32 used;
	U32 index;

	bytes = ( reader->Info.Slots + 3 ) / 4;
	used = ( reader->Info.Slots % 4 ) * 2;
	data = reader->Events->Buffers[0];

	// Hardware errors have a separate message type and carry no slot-change bitmap.
	if ( ( length != 1 + bytes ) || ( data[0] != 0x50 ) || ( ( used ) && ( data[bytes] >> used ) ) )
	{
		return;
	}

	IExec->ObtainSemaphore( &reader->Base->Lock );

	index = reader->EventNext % CCID_EVENT_HISTORY;
	event = &reader->EventHistory[index];
	event->Slots = reader->Info.Slots;
	reader->EventNext++;

	if ( reader->EventCount < CCID_EVENT_HISTORY )
	{
		reader->EventCount++;
	}

	IExec->CopyMem( data + 1, event->SlotBits, bytes );

	IExec->ReleaseSemaphore( &reader->Base->Lock );
}

// --

void
SmartCard_PollEvents( struct SmartCardReader *reader )
{
	struct USB2_IORequest *request;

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
		IExec->ObtainSemaphore( &reader->Base->Lock );

		reader->EventResult = request->io_Error == USB2Err_Device_Detached ? USB2SC_NoReader : USB2SC_USBError;

		IExec->ReleaseSemaphore( &reader->Base->Lock );

		if ( request->io_Error == USB2Err_Device_Detached )
		{
			reader->Stopped = TRUE;
		}

		return;
	}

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
