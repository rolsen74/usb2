
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

U32
TXFrameSize( const struct IOSana2Req *request )
{
	U32 length;

	length = request->ios2_DataLength;

	if ( request->ios2_Req.io_Flags & SANA2IOF_RAW )
	{
		return ( ( ( length >= 14 ) && ( length <= ETHERNET_MTU ) ) ? length : 0 );
	}

	return ( length <= ETHERNET_PAYLOAD_MTU ? length + 14 : 0 );
}

// --

S32
PrepareTXFrame( struct devUnit *unit, struct IOSana2Req *request, U8 *frame, U32 capacity, struct TxFrame *entry )
{
	struct SanaRequest *submission;

	U32 length;
	U32 header;
	U32 type;
	S32 cancelled;

	// Take the cancellation snapshot before invoking the caller's copy hook.
	IExec->ObtainSemaphore( &unit->unit_DispatchLock );

	submission = FindSanaRequest( unit, request );
	cancelled = ( ! submission ) || ( submission->Cancelled );

	IExec->ReleaseSemaphore( &unit->unit_DispatchLock );

	if ( cancelled )
	{
		return ( FALSE );
	}

#ifdef WIRED_TX_FRAME_SIZE
	length = WIRED_TX_FRAME_SIZE( unit, request, capacity );
#else
	length = TXFrameSize( request );
#endif
	header = ( request->ios2_Req.io_Flags & SANA2IOF_RAW ) ? 0 : 14;

	if ( ( ! length ) || ( length > capacity ) )
	{
		request->ios2_Req.io_Error = S2ERR_MTU_EXCEEDED;
		request->ios2_WireError = S2WERR_GENERIC_ERROR;

		return ( FALSE );
	}

	if ( ! Copy_From_Buffer( unit, request, frame + header ) )
	{
		request->ios2_Req.io_Error = S2ERR_NO_RESOURCES;
		request->ios2_WireError = S2WERR_BUFF_ERROR;

		SignalSanaEvent( unit, S2EVENT_ERROR | S2EVENT_TX | S2EVENT_BUFF );

		return ( FALSE );
	}

	if ( header )
	{
		memcpy( frame, request->ios2_DstAddr, 6 );

		memcpy( frame + 6, unit->unit_CurrentAddress, 6 );

		type = request->ios2_PacketType;
		frame[12] = type >> 8;
		frame[13] = type;
	}

#ifdef WIRED_LOCAL_TX
	if ( WIRED_LOCAL_TX( unit, request, frame, length ) )
	{
		return ( FALSE );
	}
#endif

#ifdef WIRED_VALIDATE_TX
	if ( ! WIRED_VALIDATE_TX( unit, request, frame, length ) )
	{
		return ( FALSE );
	}
#endif

	request->ios2_WireError = 0;
	entry->Request = request;
	entry->Length = length;
	entry->Type = ( (U32) frame[12] << 8 ) | frame[13];

	return ( TRUE );
}

// --

void
SubmitTX( struct devUnit *unit, struct IONode *node, U32 length )
{
	struct USB2_IORequest *usbio;

#ifndef WIRED_TX_ALLOW_ZLP
	(void) unit;
#endif
	usbio = node->USBRequest;
	usbio->io_Command = CMD_WRITE;
	usbio->io_Data = node->Buffer;
	usbio->io_Length = length;

#ifdef WIRED_TX_ALLOW_ZLP
	usbio->io_AddZeroPackets = WIRED_TX_ALLOW_ZLP( unit, length );
#endif
	node->Active = TRUE;

	IExec->SendIO( (PTR) usbio );
}

// --

int
SendPacket( struct devUnit *unit, struct IONode *node, struct IOSana2Req *request )
{
	U32 length;

	if ( ! PrepareTXFrame( unit, request, node->Buffer + WIRED_TX_HEADER_SIZE,
		node->BufferSize - WIRED_TX_HEADER_SIZE, &node->TxFrames[0] ) )
	{
		return ( FALSE );
	}

	node->TxCount = 1;

#ifdef WIRED_FRAME_TX_REQUEST
	length = WIRED_FRAME_TX_REQUEST( unit, request, node->Buffer, node->TxFrames[0].Length );
#else
	length = Wired_FrameTX( unit, node->Buffer, node->TxFrames[0].Length );
#endif

	SubmitTX( unit, node, length );

	return ( TRUE );
}

// --
