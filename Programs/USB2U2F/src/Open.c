
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "U2F.h"

#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>

// --

static BOOL
IsFIDO( struct USB2_EPResource *control, U32 number )
{
	struct USB2_SetupData *setup;
	struct USB2_IORequest *io;

	static const U8 application[] = { 0x06, 0xd0, 0xf1, 0x09, 0x01, 0xa1, 0x01 };
	U8 descriptor[512];
	U32 offset;
	U32 size;
	U8 item;
	S32 error;

	setup = control->SetupData;
	io = control->IORequests[0];
	setup->RequestType = REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface;
	setup->RequestCode = REQCODE_Get_Descriptor;
	setup->Value = LE_SWAP16( 0x2200 );
	setup->Index = LE_SWAP16( number );
	setup->Length = LE_SWAP16( sizeof( descriptor ) );
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_Command = CMD_READ;
	io->io_Data = descriptor;
	io->io_Length = sizeof( descriptor );
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = 1000000;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( ( error ) || ( io->io_Actual < sizeof( application ) ) || ( io->io_Actual >= sizeof( descriptor ) ) ||
		( memcmp( descriptor, application, sizeof( application ) ) ) )
	{
		return ( FALSE );
	}

	// FIDO HID reports are unnumbered.
	for( offset = sizeof( application ); offset < io->io_Actual; offset += size )
	{
		item = descriptor[offset++];
		size = item & 3;
		size = ( size == 3 ) ? 4 : size;

		if ( ( item == 0xfe ) || ( ( item & 0xfc ) == 0x84 ) || ( size > io->io_Actual - offset ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

BOOL
U2F_Open( struct U2FDevice *device, struct USB2_Interface *ifc )
{
	memset( device, 0, sizeof( *device ) );

	device->Reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, & ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2U2F security key", TAG_END );

	if ( ! device->Reg )
	{
		return ( FALSE );
	}

	device->In = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, ifc->IFC_Num,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_BufferSize, U2F_REPORT_SIZE, TAG_END );

	device->Out = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, ifc->IFC_Num,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_Out,
		USB2Tag_EPRes_BufferSize, U2F_REPORT_SIZE, TAG_END );

	if ( ( device->In ) && ( device->Out ) && ( device->In->EndPointMax == U2F_REPORT_SIZE ) &&
		( device->Out->EndPointMax == U2F_REPORT_SIZE ) && ( IsFIDO( device->Reg->Res_Control, ifc->IFC_Num ) ) )
	{
		return ( TRUE );
	}

	U2F_Close( device );

	return ( FALSE );
}

// --

void
U2F_Close( struct U2FDevice *device )
{
	struct Message *message;

	if ( device->In )
	{
		USB2_EPRes_Release( device->In );
	}

	if ( device->Out )
	{
		USB2_EPRes_Release( device->Out );
	}

	while( ( message = GetMsg( device->Reg->Stack_MsgPort ) ) )
	{
		ReplyMsg( message );
	}

	USB2_Reg_Unregister( device->Reg );
}

// --
