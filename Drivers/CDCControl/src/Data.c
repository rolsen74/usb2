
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
CloseChannel( struct CDCInterface *cdc, struct CDCChannel **link )
{
	struct CDCChannel *channel;

	channel = *link;

	if ( ( cdc->Info.SubClass == 0x05 ) && ( ( channel->CAPISize ) || ( channel->ReadOffset != channel->ReadSize ) ) )
	{
		cdc->CAPIOutOfSync = TRUE;
	}

	if ( channel->In )
	{
		cdc->USB->USB2_EPRes_Release( channel->In );

		channel->In = NULL;
	}

	if ( channel->Out )
	{
		cdc->USB->USB2_EPRes_Release( channel->Out );

		channel->Out = NULL;
	}

	if ( ( channel->Alternate ) && ( ! cdc->Stopped ) )
	{
		if ( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, channel->Interface, 0 ) )
		{
			if ( cdc->Info.SubClass == 0x0b )
			{
				// Keep the claim so a failed OBEX reset can be retried.
				return ( FALSE );
			}

			if ( cdc->Info.SubClass == 0x05 )
			{
				cdc->CAPIOutOfSync = TRUE;
			}
		}
	}

	*link = channel->Next;

	cdc->USB->USB2_Ifc_Declaim( cdc->Registration, channel->Interface );

	IExec->FreeVec( channel );

	return ( ! cdc->CAPIOutOfSync );
}

// --

S32
CDC_Idle( struct CDCInterface *cdc )
{
	while ( cdc->Channels )
	{
		if ( ! CloseChannel( cdc, &cdc->Channels ) )
		{
			return ( FALSE );
		}
	}

	return ( ! cdc->CAPIOutOfSync );
}

// --

static struct CDCChannel *
OpenChannel( struct CDCInterface *cdc, U8 number, U8 alternate )
{
	struct CDCChannel *channel;
	struct USB2_Interface *interface;

	S32 obex;
	S32 framed;

	interface = cdc->USB->USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &cdc->Info.FunctionID,
		cdc->Info.SubClass == 0x05 ? TAG_IGNORE : USB2Tag_Find_Class, USBCLASS_CDC_Data,
		USB2Tag_Find_InterfaceNumber, number, TAG_END );

	if ( ! interface )
	{
		return ( NULL );
	}

	channel = IExec->AllocVecTags( sizeof( *channel ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! channel )
	{
		return ( NULL );
	}

	if ( ! cdc->USB->USB2_Ifc_Claim( cdc->Registration, interface ) )
	{
		IExec->FreeVec( channel );

		return ( NULL );
	}

	obex = cdc->Info.SubClass == 0x0b;
	framed = ( obex ) || ( cdc->Info.SubClass == 0x05 );
	channel->Interface = interface;
	channel->Number = number;
	channel->Next = cdc->Channels;
	cdc->Channels = channel;

	if ( obex )
	{
		channel->Alternate = alternate;

		if ( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, interface, 0 ) )
		{
			return ( NULL );
		}
	}

	if ( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, interface, alternate ) )
	{
		CloseChannel( cdc, &cdc->Channels );

		return ( NULL );
	}

	channel->Alternate = alternate;

	channel->In = cdc->USB->USB2_EPRes_ObtainTags( cdc->Registration, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_BufferSize, framed ? USB2Val_BufferSize_MaxPacketSize : 0, TAG_END );

	channel->Out = cdc->USB->USB2_EPRes_ObtainTags( cdc->Registration, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EPDirection, EPADR_Dir_Out, TAG_END );

	if ( ( ( ! channel->In ) && ( ! channel->Out ) ) ||
		( ( framed ) && ( ( ! channel->In ) || ( ! channel->Out ) || ( ! channel->In->BufferSize ) ) ) )
	{
		CloseChannel( cdc, &cdc->Channels );

		return ( NULL );
	}

	return ( channel );
}

// --

static struct CDCChannel *
GetChannel( struct CDCInterface *cdc, U8 number, U8 alternate )
{
	struct CDCChannel **link;
	struct CDCChannel *channel;

	for ( link = &cdc->Channels; *link; link = &( *link )->Next )
	{
		channel = *link;

		if ( channel->Number != number )
		{
			continue;
		}

		if ( ( channel->Alternate == alternate ) && ( ( cdc->Info.SubClass != 0x0b ) || ( channel->In ) ) )
		{
			return ( channel );
		}

		if ( ! CloseChannel( cdc, link ) )
		{
			return ( NULL );
		}

		break;
	}

	return ( OpenChannel( cdc, number, alternate ) );
}

// --

S32
CDC_Data( struct CDCInterface *cdc, struct CDCRequest *request )
{
	const struct USB2_CDCCommand *command;
	struct CDCChannel *channel;
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	S32 read;
	S32 error;

	command = &request->Command;

	if ( ( cdc->Info.SubClass != 0x04 ) && ( cdc->Info.SubClass != 0x05 ) &&
		( cdc->Info.SubClass != 0x07 ) && ( cdc->Info.SubClass != 0x0a ) &&
		( cdc->Info.SubClass != 0x0b ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( command->Operation == USB2_CDC_IDLE )
	{
		return ( CDC_Idle( cdc ) ? USB2_CDC_OK : USB2_CDC_IO_ERROR );
	}

	if ( ( ! request->Length ) && ( command->Operation != USB2_CDC_ACTIVATE ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	if ( ( cdc->Info.SubClass != 0x05 ) && ( request->Length > USB2_CDC_MAX_TRANSFER ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	if ( cdc->Info.SubClass == 0x05 )
	{
		if ( cdc->CAPIOutOfSync )
		{
			return ( USB2_CDC_IO_ERROR );
		}

		if ( ( ! CDC_CAPIMember( cdc, command->DataInterface, command->Alternate ) ) ||
			( ( command->Operation == USB2_CDC_SEND ) && ( ! CDC_ValidCAPIMessage( request->Data, request->Length ) ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}
	}
	else if ( cdc->Info.SubClass == 0x0b )
	{
		if ( ! CDC_OBEXMember( cdc, command->DataInterface, command->Alternate ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}

		if ( ( command->Operation == USB2_CDC_SEND ) &&
			( ( request->Length < CDC_OBEX_HEADER_SIZE ) ||
			( request->Length != ( ( (U32) request->Data[1] << 8 ) | request->Data[2] ) ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}
	}
	else if ( ! CDC_HasMember( cdc, command->DataInterface ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	channel = GetChannel( cdc, command->DataInterface, command->Alternate );

	if ( ! channel )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	if ( command->Operation == USB2_CDC_ACTIVATE )
	{
		return ( USB2_CDC_OK );
	}

	read = command->Operation == USB2_CDC_RECEIVE;

	if ( ( read ) && ( cdc->Info.SubClass == 0x05 ) )
	{
		return ( CDC_ReadCAPI( cdc, channel, request ) );
	}

	if ( ( read ) && ( cdc->Info.SubClass == 0x0b ) )
	{
		return ( CDC_ReadOBEX( cdc, channel, request ) );
	}

	resource = read ? channel->In : channel->Out;

	if ( ! resource )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	io = resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = request->Data;
	io->io_Length = request->Length;
	io->io_TimeOut = CDC_TIMEOUT;
	io->io_AllowShortPackets = read;
	io->io_AddZeroPackets = ( ! read ) && ( cdc->Info.SubClass == 0x07 );

	error = IExec->DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Host_Stall )
	{
		cdc->USB->USB2_EPRes_Destall( resource );
	}

	if ( ( error ) || ( io->io_Actual > request->Length ) ||
		( ( ! read ) && ( io->io_Actual != request->Length ) ) )
	{
		if ( cdc->Info.SubClass == 0x0b )
		{
			CDC_Idle( cdc );
		}
		else if ( cdc->Info.SubClass == 0x05 )
		{
			cdc->CAPIOutOfSync = TRUE;

			if ( ! cdc->CAPIReadPending )
			{
				CDC_Idle( cdc );
			}
		}

		return ( USB2_CDC_IO_ERROR );
	}

	request->Actual = io->io_Actual;

	return ( USB2_CDC_OK );
}

// --
