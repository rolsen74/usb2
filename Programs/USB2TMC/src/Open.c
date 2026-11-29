
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

static BOOL
TMC_GetCapabilities( struct TMCDevice *device, U32 number )
{
	struct USB2_EPResource *control;
	struct USB2_SetupData *setup;
	struct USB2_IORequest *io;

	U8 capabilities[24];
	S32 error;

	control = device->Reg->Res_Control;
	setup = control->SetupData;
	io = control->IORequests[0];
	setup->RequestType = REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = 7; // GET_CAPABILITIES
	setup->Value = 0;
	setup->Index = LE_SWAP16( number );
	setup->Length = LE_SWAP16( sizeof( capabilities ) );
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_Command = CMD_READ;
	io->io_Data = capabilities;
	io->io_Length = sizeof( capabilities );
	io->io_AllowShortPackets = FALSE;
	io->io_TimeOut = TMC_TIMEOUT;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( ( error ) || ( io->io_Actual != sizeof( capabilities ) ) || ( capabilities[0] != 1 ) )
	{
		FPrintf( ErrorOutput(), "USBTMC GET_CAPABILITIES failed (%ld, %lu bytes).\n", error, io->io_Actual );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

BOOL
TMC_Open( struct TMCDevice *device, struct USB2_Interface *ifc )
{
	device->Tag = 0;

	device->Reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, & ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2TMC instrument", TAG_END );

	if ( ! device->Reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the instrument interface.\n" );

		return ( FALSE );
	}

	device->In = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, ifc->IFC_Num,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_BufferSize, TMC_BUFFER, TAG_END );

	device->Out = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, ifc->IFC_Num,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EPDirection, EPADR_Dir_Out,
		USB2Tag_EPRes_BufferSize, TMC_BUFFER, TAG_END );

	if ( ( ! device->In ) || ( ! device->Out ) )
	{
		FPrintf( ErrorOutput(), "Could not obtain the instrument's bulk endpoints.\n" );

		return ( FALSE );
	}

	return ( TMC_GetCapabilities( device, ifc->IFC_Num ) );
}

// --

void
TMC_Close( struct TMCDevice *device )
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

	if ( device->Reg )
	{
		while( ( message = GetMsg( device->Reg->Stack_MsgPort ) ) )
		{
			ReplyMsg( message );
		}

		USB2_Reg_Unregister( device->Reg );
	}
}

// --
