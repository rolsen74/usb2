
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
	request->Actual = cdc->ConfigSize;

	if ( ! cdc->Config )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	if ( request->Length < cdc->ConfigSize )
	{
		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( cdc->Config, request->Data, cdc->ConfigSize );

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

	if ( command->Operation == USB2_CDC_DATA_MEMBERS )
	{
		if ( ( cdc->Info.SubClass != 4 ) && ( cdc->Info.SubClass != 5 ) &&
			( cdc->Info.SubClass != 7 ) && ( cdc->Info.SubClass != 0x0a ) && ( cdc->Info.SubClass != 0x0b ) )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		request->Actual = sizeof( cdc->DataMembers );

		if ( request->Length < request->Actual )
		{
			return ( USB2_CDC_SHORT_BUFFER );
		}

		IExec->CopyMem( cdc->DataMembers, request->Data, request->Actual );

		return ( USB2_CDC_OK );
	}

	if ( ( command->Operation == USB2_CDC_NOTIFY ) || ( command->Operation == USB2_CDC_NOTIFY_ENDPOINT ) )
	{
		return ( CDC_Notify( cdc, request ) );
	}

	if ( ( command->Operation == USB2_CDC_RECEIVE ) || ( command->Operation == USB2_CDC_SEND ) ||
		( command->Operation == USB2_CDC_IDLE ) || ( command->Operation == USB2_CDC_ACTIVATE ) ||
		( command->Operation == USB2_CDC_ISO_RECEIVE ) || ( command->Operation == USB2_CDC_ISO_SEND ) ||
		( command->Operation == USB2_CDC_ISO_INFO ) || ( command->Operation == USB2_CDC_ISO_DUPLEX ) ||
		( command->Operation == USB2_CDC_ISO_STREAM ) || ( command->Operation == USB2_CDC_WRAPPER_RECEIVE ) ||
		( command->Operation == USB2_CDC_WRAPPER_SEND ) )
	{
		return ( CDC_Data( cdc, request ) );
	}

	rule = CDC_Rule( cdc->Info.SubClass, command, request->Length );

	if ( ( cdc->Info.SubClass == 0x09 ) &&
		( ( ! cdc->Info.Protocol ) || ( ! cdc->MaxCommand ) ||
		( ( command->Request == 0x00 ) && ( request->Length > cdc->MaxCommand ) ) ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( ! rule )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( ( cdc->Info.SubClass == 0x07 ) && ( ! CDC_ATMRequest( cdc, request ) ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( ( cdc->Info.SubClass == 0x03 ) && ( ! CDC_TelephoneRequest( cdc, request ) ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( ( cdc->Info.SubClass == 0x04 ) && ( ! CDC_ISDNRequest( cdc, request ) ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( cdc->Info.SubClass == 0x01 )
	{
		if ( ( ( command->Request == 0x10 ) || ( command->Request == 0x15 ) ) &&
			( ! ( cdc->DirectLineCapabilities & CDC_DIRECT_LINE_AUX ) ) )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		if ( ( command->Request >= 0x12 ) && ( command->Request <= 0x14 ) &&
			( ! ( cdc->DirectLineCapabilities & CDC_DIRECT_LINE_PULSE ) ) )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}
	}

	if ( ( command->Operation == USB2_CDC_READ ) && ( ! request->Length ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	resource = cdc->Registration->Res_Control;

	if ( ( ! resource ) || ( ! resource->SetupData ) || ( ! resource->IORequests ) || ( ! resource->IORequests[0] ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	if ( ( cdc->Info.SubClass == 0x07 ) && ( command->Request == CDC_ATM_SET_FORMAT ) &&
		( ! CDC_ATMPrepareFormat( cdc, command->Value ) ) )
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

	if ( ( cdc->Info.SubClass == 0x07 ) && ( command->Request == CDC_ATM_SET_VC ) )
	{
		cdc->ATMVirtualCircuit = FALSE;
	}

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

	if ( cdc->Info.SubClass == 0x07 )
	{
		if ( command->Request == CDC_ATM_SET_FORMAT )
		{
			if ( ! CDC_ATMFinishFormat( cdc, command->Value ) )
			{
				return ( USB2_CDC_IO_ERROR );
			}
		}
		else if ( command->Request == CDC_ATM_SET_VC )
		{
			cdc->ATMVirtualCircuit = TRUE;
		}
	}

	// PSTN line status has a ten-byte header and four bytes per call.
	if ( ( cdc->Info.SubClass == 0x03 ) && ( command->Request == 0x35 ) &&
		( ( request->Actual != ( request->Data[0] | ( (U32) request->Data[1] << 8 ) ) ) ||
		( ( request->Actual - 10 ) % 4 ) ) )
	{
		request->Actual = 0;

		return ( USB2_CDC_IO_ERROR );
	}

	return ( USB2_CDC_OK );
}

// --
