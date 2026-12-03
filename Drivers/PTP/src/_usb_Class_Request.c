
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

// Return the actual byte count, or all ones on a transport error.
U32
_usb_Class_Request( struct USB_Struct *us, U8 code, U32 read, PTR data, U16 length )
{
	struct USB2_EPResource *control;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	control = us->us_Register->Res_Control;
	io = control->IORequests[0];
	setup = control->SetupData;

	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = code;
	setup->Value = 0;
	setup->Index = LE_SWAP16( us->us_StartMsg->InterfaceDescriptor->InterfaceNumber );
	setup->Length = LE_SWAP16( length );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Length = length;
	io->io_Data = data;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_TimeOut = 1000000;
	io->io_AllowShortPackets = read;

	DoIO( (PTR) io );

	io->io_Data = NULL;
	io->io_Length = 0;

	if ( io->io_Error == USB2Err_Device_Detached )
	{
		us->us_Detached = TRUE;
	}

	return ( ( io->io_Error || ( io->io_Actual > length ) ) ? ~0U : io->io_Actual );
}

// --
