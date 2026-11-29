
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/Wacom.h"

// --

static S32
Wacom_Report( struct WacomTablet *tablet, S32 read, U8 *data, U16 size )
{
	struct USB2_EPResource *control;
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *sd;

	U16 type;

	control = tablet->Registration->Res_Control;
	ioreq = control->IORequests[0];
	sd = control->SetupData;
	type = read ? 1 : 3;
	sd->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	sd->RequestCode = read ? 0x01 : 0x09;
	sd->Value = LE_SWAP16( ( type << 8 ) | WACOM_REPORT_ID );
	sd->Index = 0;
	sd->Length = LE_SWAP16( size );
	ioreq->io_Command = read ? CMD_READ : CMD_WRITE;
	ioreq->io_Data = data;
	ioreq->io_Length = size;
	ioreq->io_SetupData = sd;
	ioreq->io_SetupLength = sizeof( *sd );
	ioreq->io_TimeOut = 1000000;

	IExec->DoIO( (PTR) ioreq );

	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;

	return ( ( ! ioreq->io_Error ) && ( ioreq->io_Actual == size ) );
}

// --

S32
Wacom_Probe( struct USB2_DriverMessage *msg )
{
	static const U8 manufacturer[] = { 10, DSCTYPE_String, 'Q', 0, 'E', 0, 'M', 0, 'U', 0 };

	U8 name[sizeof( manufacturer )];
	U32 index;

	if ( ( ! msg ) || ( ! msg->IUSB2 ) || ( ! msg->Interface ) || ( ! msg->InterfaceDescriptor ) ||
		( msg->VendorID != 0x056a ) || ( msg->DeviceID != 0x0000 ) ||
		( msg->InterfaceDescriptor->InterfaceClass != USBCLASS_HID ) ||
		( msg->InterfaceDescriptor->InterfaceNumber ) || ( msg->InterfaceDescriptor->AlternateSetting ) )
	{
		return ( FALSE );
	}

	if ( msg->IUSB2->USB2_Attr_Get( msg->Interface->FKT_ID, USB2Tag_Attr_ManufacturerStr,
		name, sizeof( name ) ) != sizeof( name ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < sizeof( name ); index++ )
	{
		if ( name[index] != manufacturer[index] )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

S32
Wacom_Init( struct WacomTablet *tablet )
{
	struct USB2_EPResource *control;

	U8 mode[2];
	U8 input[WACOM_REPORT_SIZE];

	control = tablet->Registration->Res_Control;

	if ( ( ! control ) || ( ! control->IORequests ) || ( ! control->IORequests[0] ) || ( ! control->SetupData ) )
	{
		return ( FALSE );
	}

	mode[0] = WACOM_REPORT_ID;
	mode[1] = WACOM_REPORT_ID;

	if ( ! Wacom_Report( tablet, FALSE, mode, sizeof( mode ) ) )
	{
		return ( FALSE );
	}

	// Poll once so QEMU installs its absolute pointer handler before host input arrives.
	Wacom_Report( tablet, TRUE, input, sizeof( input ) );

	return ( TRUE );
}

// --
