
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"
#include "PID.h"

// --

SEC_CODE U32
HID_PID_Length( const struct HIDData *hd, U8 id, U8 type )
{
	const struct HID_ReportLayout *layout;

	U32 kind;

	if ( ( type != USB2_PID_OUTPUT ) && ( type != USB2_PID_FEATURE ) )
	{
		return ( 0 );
	}

	layout = hd->Layouts[id];
	kind = type - 1;

	if ( ( ! layout ) || ( ! ( layout->PIDTypes & ( 1U << kind ) ) ) )
	{
		return ( 0 );
	}

	return ( ( layout->Bits[kind] + 7 ) / 8 );
}

// --

SEC_CODE U32
HID_PID_Control( struct USBBase *usbbase, struct HIDData *hd, U8 id, U8 type, U8 read, U8 *data, U32 length )
{
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	io = hd->Res_Control->IORequests[0];
	setup = hd->Res_Control->SetupData;
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = read ? REQCODE_Get_Report : REQCODE_Set_Report;
	setup->Value = LE_SWAP16( ( type << 8 ) | id );
	setup->Index = LE_SWAP16( hd->StartMsg->InterfaceDescriptor->InterfaceNumber );
	setup->Length = LE_SWAP16( length );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_TimeOut = 1000000;

	IO_DO( io );

	io->io_Data = NULL;
	io->io_Length = 0;

	return ( ( ! io->io_Error ) && ( io->io_Actual == length ) && ( ( ! id ) || ( data[0] == id ) ) );
}

// --

SEC_CODE U32
HID_PID_Transfer( struct USBBase *usbbase, struct HIDData *hd, struct HID_PIDCommand *request )
{
	struct USB2_PIDTransfer *transfer;

	U32 length;
	U32 result;

	transfer = request->Transfer;

	length = HID_PID_Length( hd, transfer->ReportID, transfer->ReportType );

	if ( ( ! length ) || ( length != request->Size - sizeof( *transfer ) ) ||
		( ( ! transfer->Read ) && ( transfer->ReportID ) && ( transfer->Data[0] != transfer->ReportID ) ) )
	{
		return ( 0 );
	}

	SEMAPHORE_OBTAIN( &hd->Semaphore );

	result = HID_PID_Control( usbbase, hd, transfer->ReportID, transfer->ReportType, transfer->Read, transfer->Data, length );

	SEMAPHORE_RELEASE( &hd->Semaphore );

	return ( result ? request->Size : 0 );
}

// --
