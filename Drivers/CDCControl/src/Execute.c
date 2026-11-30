
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

static S32
GetDescriptors( struct CDCInterface *cdc, struct CDCRequest *request )
{
	U32 size;

	if ( cdc->USB->USB2_Attr_Get( cdc->Info.FunctionID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	request->Actual = size;

	if ( request->Length < size )
	{
		return ( USB2_CDC_SHORT_BUFFER );
	}

	if ( cdc->USB->USB2_Attr_Get( cdc->Info.FunctionID, USB2Tag_Attr_ConfigDesc, request->Data, size ) != size )
	{
		request->Actual = 0;

		return ( USB2_CDC_IO_ERROR );
	}

	return ( USB2_CDC_OK );
}

// --

S32
CDC_Execute( struct CDCInterface *cdc, struct CDCRequest *request )
{
	const struct CDCControlRule *rule;
	const struct USB2_CDCCommand *command;
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 read;
	S32 error;

	command = &request->Command;

	if ( command->Operation == USB2_CDC_DESCRIPTORS )
	{
		return ( GetDescriptors( cdc, request ) );
	}

	rule = CDC_Rule( cdc->Info.SubClass, command, request->Length );

	if ( ! rule )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	resource = cdc->Registration->Res_Control;

	if ( ( ! resource ) || ( ! resource->SetupData ) || ( ! resource->IORequests ) || ( ! resource->IORequests[0] ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	io = resource->IORequests[0];
	setup = resource->SetupData;
	read = command->Operation == USB2_CDC_READ;
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = command->Request;
	setup->Value = LE_SWAP16( command->Value );
	setup->Index = LE_SWAP16( cdc->Info.InterfaceNumber );
	setup->Length = LE_SWAP16( request->Length );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = request->Data;
	io->io_Length = request->Length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_TimeOut = CDC_TIMEOUT;
	io->io_AllowShortPackets = read;

	error = IExec->DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Host_Stall )
	{
		cdc->USB->USB2_EPRes_Destall( resource );
	}

	if ( ( error ) || ( io->io_Actual < rule->Minimum ) || ( io->io_Actual > request->Length ) ||
		( ( ! read ) && ( io->io_Actual != request->Length ) ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	request->Actual = io->io_Actual;

	return ( USB2_CDC_OK );
}

// --
