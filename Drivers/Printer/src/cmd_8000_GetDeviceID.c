
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include <devices/usb2printer.h>

// --

static S32
ReadControl( struct PrinterUnit *unit, struct IOStdReq *request, U8 type, U8 command, U16 value, U16 index, PTR data, U16 length )
{
	struct USB2_EPResource *epr;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;
	struct USB2_SetupData saved;

	S32 actual;
	S32 error;
	U32 timeout;
	U8 allowShort;

	epr = unit->unit_USB_Register->Res_Control;
	io = epr->IORequests[0];
	setup = epr->SetupData;
	saved = *setup;
	timeout = io->io_TimeOut;
	allowShort = io->io_AllowShortPackets;

	setup->RequestType = type;
	setup->RequestCode = command;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = length;
	io->io_Actual = 0;
	io->io_TimeOut = 500000;
	io->io_AllowShortPackets = TRUE;

	error = Printer_ControlIO( unit, (PTR) request );

	actual = error ? error : (S32) io->io_Actual;
	io->io_Data = NULL;
	io->io_TimeOut = timeout;
	io->io_AllowShortPackets = allowShort;
	*setup = saved;

	if ( actual == USB2Err_Device_Detached )
	{
		unit->unit_Detached = TRUE;
	}

	return ( actual );
}

// --

static S32
ConfigurationIndex( struct PrinterUnit *unit, struct IOStdReq *request )
{
	struct USB2_Device_Desc device;

	U8 config[9];
	U8 active;
	U32 index;
	S32 actual;

	if ( USB2_Attr_Get( unit->unit_USB_Register->FKT_ID, USB2Tag_Attr_DeviceDesc, &device, sizeof( device ) ) != sizeof( device ) )
	{
		return ( -1 );
	}

	actual = ReadControl( unit, request, REQTYPE_Read | REQTYPE_Device, REQCODE_Get_Configuration, 0, 0, &active, 1 );

	if ( ( actual != 1 ) || ( ! active ) )
	{
		return ( -1 );
	}

	for ( index = 0 ; index < device.NumConfigurations ; index++ )
	{
		actual = ReadControl( unit, request, REQTYPE_Read | REQTYPE_Device, REQCODE_Get_Descriptor,
			( DSCTYPE_Configuration << 8 ) | index, 0, config, sizeof( config ) );

		if ( ( actual != (S32) sizeof( config ) ) || ( config[0] != sizeof( config ) ) || ( config[1] != DSCTYPE_Configuration ) )
		{
			return ( -1 );
		}

		if ( config[5] == active )
		{
			return ( index );
		}
	}

	return ( -1 );
}

// --

static void
Cmd_GetDeviceID( struct PrinterUnit *unit, struct IOStdReq *request )
{
	U8 *id;
	U8 alternate;
	U8 interface;
	U16 capacity;
	U16 length;
	S32 config;
	S32 actual;

	request->io_Actual = 0;
	request->io_Error = ParErr_LineErr;
	id = request->io_Data;
	interface = unit->unit_USB_Interface->IFC_Num;
	capacity = request->io_Length > USB2PRINTER_DEVICE_ID_MAX ? USB2PRINTER_DEVICE_ID_MAX : request->io_Length;

	if ( ( ! id ) || ( capacity < 2 ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		goto done;
	}

	config = ConfigurationIndex( unit, request );

	if ( config < 0 )
	{
		goto done;
	}

	actual = ReadControl( unit, request, REQTYPE_Read | REQTYPE_Interface, REQCODE_Get_Interface, 0, interface, &alternate, 1 );

	if ( actual != 1 )
	{
		goto done;
	}

	actual = ReadControl( unit, request, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, USBPRT_REQC_GET_DEVICE_ID,
		config, ( (U16) interface << 8 ) | alternate, id, capacity );

	if ( actual == USB2Err_Host_Stall )
	{
		request->io_Error = IOERR_NOCMD;

		goto done;
	}

	if ( ( actual < 2 ) || ( actual > capacity ) )
	{
		goto done;
	}

	length = ( (U16) id[0] << 8 ) | id[1];

	if ( ( length > capacity ) && ( actual == capacity ) )
	{
		request->io_Error = IOERR_BADLENGTH;
	}
	else if ( ( length > 2 ) && ( length <= actual ) )
	{
		request->io_Error = 0;
		request->io_Actual = length;
	}

done:

	if ( unit->unit_Detached )
	{
		request->io_Error = ParErr_NotOpen;
	}

	Printer_Reply( unit, (PTR) request );
}

// --
