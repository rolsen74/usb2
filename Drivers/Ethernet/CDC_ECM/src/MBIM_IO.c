
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

#include <devices/timer.h>

// --

S32
MBIM_OpenTransport( struct devUnit *unit )
{
	IExec->NewList( &unit->unit_MBIMStreams );

	unit->unit_MBIMReply = IExec->AllocVecTags( MBIM_LOGICAL_BUFFER + unit->unit_MBIMControlSize, TAG_END );

	if ( ! unit->unit_MBIMReply )
	{
		return ( FALSE );
	}

	unit->unit_MBIMWatchPort = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! unit->unit_MBIMWatchPort )
	{
		goto bailout;
	}

	unit->unit_MBIMWatch = IExec->AllocSysObjectTags( ASOT_IOREQUEST,
		ASOIOR_Size, sizeof( *unit->unit_MBIMWatch ), ASOIOR_ReplyPort, unit->unit_MBIMWatchPort, TAG_END );

	if ( ! unit->unit_MBIMWatch )
	{
		goto bailout;
	}

	if ( IExec->OpenDevice( TIMERNAME, UNIT_MICROHZ, &unit->unit_MBIMWatch->Request, 0 ) )
	{
		unit->unit_MBIMWatch->Request.io_Device = NULL;

		goto bailout;
	}

	return ( TRUE );

bailout:
	MBIM_CloseTransport( unit );

	return ( FALSE );
}

// --

void
MBIM_CloseTransport( struct devUnit *unit )
{
	struct IORequest *request;

	if ( unit->unit_MBIMWatch )
	{
		request = &unit->unit_MBIMWatch->Request;

		if ( request->io_Device )
		{
			IExec->CloseDevice( request );
		}

		IExec->FreeSysObject( ASOT_IOREQUEST, request );

		unit->unit_MBIMWatch = NULL;
	}

	if ( unit->unit_MBIMWatchPort )
	{
		IExec->FreeSysObject( ASOT_PORT, unit->unit_MBIMWatchPort );

		unit->unit_MBIMWatchPort = NULL;
	}

	IExec->FreeVec( unit->unit_MBIMReply );

	unit->unit_MBIMReply = NULL;
	unit->unit_MBIMPendingResponses = 0;
	unit->unit_MBIMIndicationState.Next = 0;
}

// --

S32
MBIM_TimedIO( struct devUnit *unit, struct USB2_IORequest *io, U32 timeout )
{
	struct IORequest *usb;
	struct IORequest *timer;

	U32 signals;
	S32 expired;
	S32 error;

	usb = (PTR) io;
	timer = &unit->unit_MBIMWatch->Request;
	signals = ( 1UL << usb->io_Message.mn_ReplyPort->mp_SigBit ) |
		( 1UL << unit->unit_MBIMWatchPort->mp_SigBit );
	timer->io_Command = TR_ADDREQUEST;
	unit->unit_MBIMWatch->Time.Seconds = timeout / 1000000U;
	unit->unit_MBIMWatch->Time.Microseconds = timeout % 1000000U;
	io->io_TimeOut = timeout;

	IExec->SendIO( timer );

	IExec->SendIO( usb );

	while( ( ! IExec->CheckIO( usb ) ) && ( ! IExec->CheckIO( timer ) ) )
	{
		IExec->Wait( signals );
	}

	expired = ! IExec->CheckIO( usb );

	if ( expired )
	{
		IExec->AbortIO( usb );
	}

	error = IExec->WaitIO( usb );

	if ( ! IExec->CheckIO( timer ) )
	{
		IExec->AbortIO( timer );
	}

	IExec->WaitIO( timer );

	return ( expired ? USB2Err_Host_Timeout : error );
}

// --

S32
MBIM_Control( struct devUnit *unit, U8 *message, U16 length, S32 read, U32 timeout )
{
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 error;
	U8 short_packets;

	io = unit->unit_USBControlIOReq;
	setup = unit->unit_USBRegister->Res_Control->SetupData;
	short_packets = io->io_AllowShortPackets;
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = read ? 1 : 0;
	setup->Value = 0;
	setup->Index = LE_SWAP16( unit->unit_USBInterface->IFC_Num );
	setup->Length = LE_SWAP16( length );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Length = length;
	io->io_Data = message;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_AllowShortPackets = read;

	error = MBIM_TimedIO( unit, io, timeout );

	io->io_Data = NULL;
	io->io_AllowShortPackets = short_packets;

	if ( error )
	{
		return ( error );
	}

	return ( ( ( io->io_Actual > length ) || ( ( ! read ) && ( io->io_Actual != length ) ) ) ? IOERR_BADLENGTH : 0 );
}

// --
