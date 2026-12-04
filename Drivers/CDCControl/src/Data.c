
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

static void
ReleaseEndpoints( struct CDCInterface *cdc, struct CDCChannel *channel )
{
	if ( cdc->Info.SubClass == 0x07 )
	{
		cdc->ATMFormat = 0;
		cdc->ATMVirtualCircuit = FALSE;
		channel->ATMPaused = FALSE;
		channel->ATMSize = 0;
		channel->ATMShort = FALSE;
		channel->ATMReady = FALSE;
		channel->ATMFramer.Sync = FALSE;
		channel->ATMFramer.Size = 0;
		channel->ATMISOOffset = 0;
		channel->ATMISOStream = FALSE;
		channel->ATMISORaw = FALSE;
		channel->ReadSize = 0;
		channel->ReadOffset = 0;

		if ( channel->ATMRecord )
		{
			IExec->FreeVec( channel->ATMRecord );

			channel->ATMRecord = NULL;
		}

		if ( channel->ATMISORecord )
		{
			IExec->FreeVec( channel->ATMISORecord );

			channel->ATMISORecord = NULL;
		}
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
}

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

	channel->Closing = TRUE;

	ReleaseEndpoints( cdc, channel );

	if ( ! cdc->Detached )
	{
		if ( ( ( channel->Alternate ) || ( channel->ISDNWrapperFault ) ) &&
			( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, channel->Interface,
				channel->ISDNWrapperFault ? USB2_IFC_ALT_FORCE : 0 ) ) )
		{
			if ( cdc->Info.SubClass == 0x05 )
			{
				cdc->CAPIOutOfSync = TRUE;
			}

			return ( FALSE );
		}

		if ( ! cdc->USB->USB2_Ifc_Declaim( cdc->Registration, channel->Interface ) )
		{
			return ( FALSE );
		}
	}

	*link = channel->Next;

	IExec->FreeVec( channel );

	return ( TRUE );
}

// --

S32
CDC_Idle( struct CDCInterface *cdc )
{
	struct CDCChannel **link;

	S32 idle;

	link = &cdc->Channels;
	idle = TRUE;

	while ( *link )
	{
		if ( ! CloseChannel( cdc, link ) )
		{
			idle = FALSE;
			link = &( *link )->Next;
		}
	}

	return ( ( idle ) && ( ! cdc->CAPIOutOfSync ) );
}

// --

static S32
ObtainEndpoints( struct CDCInterface *cdc, struct CDCChannel *channel, S32 framed, const struct CDCISDNEndpoints *isdn_endpoints )
{
	S32 iso_queue;

	iso_queue = ( isdn_endpoints ) && ( ( isdn_endpoints->In.Type == EPATT_Type_Isochronous ) ||
		( isdn_endpoints->Out.Type == EPATT_Type_Isochronous ) );

	if ( ( ! isdn_endpoints ) || ( isdn_endpoints->In.Type ) )
	{
		channel->In = cdc->USB->USB2_EPRes_ObtainTags( cdc->Registration, USB2Tag_EPRes_InterfaceNr, channel->Number,
			USB2Tag_EPRes_EPType, isdn_endpoints ? isdn_endpoints->In.Type : EPATT_Type_Bulk,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
			( isdn_endpoints && isdn_endpoints->In.Address ) ? USB2Tag_EPRes_EndPointNr : TAG_IGNORE,
			isdn_endpoints ? (U32) isdn_endpoints->In.Address : 0,
			iso_queue ? USB2Tag_EPRes_NrOfIORequest : TAG_IGNORE, CDC_ISO_QUEUE_DEPTH,
			USB2Tag_EPRes_BufferSize, framed ? USB2Val_BufferSize_MaxPacketSize : 0, TAG_END );
	}

	if ( ( ! isdn_endpoints ) || ( isdn_endpoints->Out.Type ) )
	{
		channel->Out = cdc->USB->USB2_EPRes_ObtainTags( cdc->Registration, USB2Tag_EPRes_InterfaceNr, channel->Number,
			USB2Tag_EPRes_EPType, isdn_endpoints ? isdn_endpoints->Out.Type : EPATT_Type_Bulk,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_Out,
			( isdn_endpoints && isdn_endpoints->Out.Address ) ? USB2Tag_EPRes_EndPointNr : TAG_IGNORE,
			isdn_endpoints ? (U32) isdn_endpoints->Out.Address : 0,
			iso_queue ? USB2Tag_EPRes_NrOfIORequest : TAG_IGNORE, CDC_ISO_QUEUE_DEPTH, TAG_END );
	}

	if ( ( cdc->Info.SubClass == 0x07 ) && ( channel->In ) &&
		( isdn_endpoints ) && ( isdn_endpoints->In.Type == EPATT_Type_Bulk ) &&
		( ( ! channel->In->EndPointMax ) || ( channel->In->EndPointMax > channel->In->BufferSize ) ) )
	{
		return ( FALSE );
	}

	if ( isdn_endpoints )
	{
		return ( ( ( ! ( isdn_endpoints->In.Type ) ) || ( channel->In ) ) &&
			( ( ! ( isdn_endpoints->Out.Type ) ) || ( channel->Out ) ) );
	}

	return ( framed ? ( ( channel->In ) && ( channel->Out ) && ( channel->In->BufferSize ) )
		: ( ( channel->In ) || ( channel->Out ) ) );
}

// --

static struct CDCChannel *
OpenChannel( struct CDCInterface *cdc, U8 number, U8 alternate, const struct CDCISDNEndpoints *isdn_endpoints )
{
	struct CDCChannel *channel;
	struct USB2_Interface *interface;

	S32 obex;
	S32 atm;
	S32 framed;

	interface = cdc->USB->USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &cdc->Info.FunctionID,
		( ( isdn_endpoints ) || ( cdc->Info.SubClass == 0x05 ) ) ? TAG_IGNORE : USB2Tag_Find_Class, USBCLASS_CDC_Data,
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
	atm = cdc->Info.SubClass == 0x07;
	framed = ( obex ) || ( atm ) || ( cdc->Info.SubClass == 0x05 ) ||
		( ( cdc->Info.SubClass == 0x04 ) && ( isdn_endpoints ) &&
		  ( isdn_endpoints->In.Type == EPATT_Type_Bulk ) );
	channel->Interface = interface;
	channel->Number = number;
	channel->Next = cdc->Channels;
	cdc->Channels = channel;

	if ( isdn_endpoints )
	{
		channel->Alternate = alternate;
	}

	if ( atm )
	{
		cdc->ATMVirtualCircuit = FALSE;
	}

	if ( ( obex ) || ( atm ) )
	{
		channel->Alternate = alternate;

		if ( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, interface, 0 ) )
		{
			CloseChannel( cdc, &cdc->Channels );

			return ( NULL );
		}
	}

	if ( atm )
	{
		channel->ATMPaused = TRUE;

		return ( channel );
	}

	if ( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, interface, alternate ) )
	{
		CloseChannel( cdc, &cdc->Channels );

		return ( NULL );
	}

	channel->Alternate = alternate;

	if ( ! ObtainEndpoints( cdc, channel, framed, isdn_endpoints ) )
	{
		CloseChannel( cdc, &cdc->Channels );

		return ( NULL );
	}

	return ( channel );
}

// --

static struct CDCChannel *
GetChannel( struct CDCInterface *cdc, U8 number, U8 alternate, const struct CDCISDNEndpoints *isdn_endpoints, S32 *opened )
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

		if ( ( ! channel->Closing ) && ( channel->Alternate == alternate ) &&
			( ( ( cdc->Info.SubClass != 0x04 ) && ( cdc->Info.SubClass != 0x07 ) &&
				( cdc->Info.SubClass != 0x0b ) ) || ( channel->In ) ||
				( ( cdc->Info.SubClass == 0x04 ) && ( channel->Out ) ) || ( channel->ATMPaused ) ) )
		{
			return ( channel );
		}

		if ( ( ! CloseChannel( cdc, link ) ) || ( cdc->CAPIOutOfSync ) )
		{
			return ( NULL );
		}

		break;
	}

	channel = OpenChannel( cdc, number, alternate, isdn_endpoints );

	if ( ( channel ) && ( opened ) )
	{
		*opened = TRUE;
	}

	return ( channel );
}

// --

S32
CDC_ATMPrepareFormat( struct CDCInterface *cdc, U8 format )
{
	struct CDCChannel *channel;

	channel = cdc->Channels;

	if ( ( channel->ATMPaused ) || ( ( cdc->ATMFormat == format ) && ( channel->In ) && ( channel->Out ) ) )
	{
		return ( TRUE );
	}

	// Select the endpoint-free alternate before the format request.
	ReleaseEndpoints( cdc, channel );

	if ( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, channel->Interface, 0 ) )
	{
		return ( FALSE );
	}

	channel->ATMPaused = TRUE;

	return ( TRUE );
}

// --

S32
CDC_ATMFinishFormat( struct CDCInterface *cdc, U8 format )
{
	struct CDCChannel *channel;
	struct CDCISDNEndpoints endpoints;

	channel = cdc->Channels;

	if ( channel->ATMPaused )
	{
		channel->ATMPaused = FALSE;

		if ( ( ! CDC_ATMEndpoints( cdc, channel->Number, channel->Alternate, &endpoints ) ) ||
			( ! cdc->USB->USB2_Ifc_SetAlt( cdc->Registration, channel->Interface, channel->Alternate ) ) ||
			( ! ObtainEndpoints( cdc, channel, TRUE, &endpoints ) ) )
		{
			CDC_Idle( cdc );

			return ( FALSE );
		}
	}

	cdc->ATMFormat = format;

	return ( TRUE );
}

// --

S32
CDC_Data( struct CDCInterface *cdc, struct CDCRequest *request )
{
	const struct USB2_CDCCommand *command;
	struct CDCChannel *channel;
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	struct CDCISDNEndpoints isdn;
	struct CDCISDNEndpoints second;
	struct CDCISDNEndpoints active;
	struct CDCChannel *out_channel;
	struct CDCChannel **link;
	struct CDCChannel stream_channel;
	const struct CDCISDNEndpoints *isdn_endpoints;
	const struct CDCISDNEndpoint *endpoint;
	struct USB2_ISOContinuation continuation;

	U32 limit_size;
	U32 batch_usecs;
	U32 terminal;
	U8 out_number;
	U8 out_alternate;
	U8 type;
	S32 iso;
	S32 iso_info;
	S32 duplex;
	S32 stream;
	S32 framed_iso;
	S32 use_in;
	S32 use_out;
	S32 split;
	S32 opened;
	S32 read;
	S32 wrapper;
	S32 atm;
	S32 error;

	command = &request->Command;
	atm = cdc->Info.SubClass == 0x07;
	isdn_endpoints = NULL;
	endpoint = NULL;
	iso = ( command->Operation == USB2_CDC_ISO_RECEIVE ) || ( command->Operation == USB2_CDC_ISO_SEND );
	iso_info = command->Operation == USB2_CDC_ISO_INFO;
	stream = command->Operation == USB2_CDC_ISO_STREAM;
	duplex = ( command->Operation == USB2_CDC_ISO_DUPLEX ) || ( stream );
	split = ( stream ) && ( command->Request == USB2_CDC_STREAM_SPLIT );
	framed_iso = ( stream ) && ( command->Request == USB2_CDC_STREAM_ATM_FRAMED_IN );
	use_in = ( ! stream ) || ( command->Request != USB2_CDC_STREAM_OUT );
	use_out = ( ! stream ) || ( ( command->Request != USB2_CDC_STREAM_IN ) && ( ! framed_iso ) );
	out_number = command->Reserved & 255;
	out_alternate = command->Reserved >> 8;
	opened = FALSE;
	read = ( command->Operation == USB2_CDC_RECEIVE ) || ( command->Operation == USB2_CDC_ISO_RECEIVE ) ||
		( command->Operation == USB2_CDC_WRAPPER_RECEIVE );
	wrapper = ( command->Operation == USB2_CDC_WRAPPER_RECEIVE ) || ( command->Operation == USB2_CDC_WRAPPER_SEND );

	if ( wrapper )
	{
		if ( ( cdc->Info.SubClass != 4 ) || ( ! ( cdc->ISDN.WrapperDirections[command->DataInterface] &
			( read ? CDC_ISDN_DATA_IN : CDC_ISDN_DATA_OUT ) ) ) )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		if ( ( ! read ) && ( ( request->Length < USB2_CDC_WRAPPER_HEADER_SIZE ) ||
			( request->Length != ( request->Data[0] | ( (U32) request->Data[1] << 8 ) ) ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}
	}

	if ( ( framed_iso ) && ( ! atm ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	if ( ( ( iso ) || ( iso_info ) || ( duplex ) ) && ( cdc->Info.SubClass != 0x04 ) && ( ! atm ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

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

	if ( ( ! request->Length ) && ( command->Operation != USB2_CDC_ACTIVATE ) && ( ! iso_info ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	if ( ( cdc->Info.SubClass != 0x05 ) && ( ! duplex ) && ( request->Length > USB2_CDC_MAX_TRANSFER ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	if ( ( cdc->Info.SubClass == 0x04 ) || ( atm ) )
	{
		if ( atm ? ! CDC_ATMEndpoints( cdc, command->DataInterface, command->Alternate, &isdn )
			: ( ( ! CDC_HasMember( cdc, command->DataInterface ) ) ||
				  ( ! CDC_ISDNEndpoints( cdc, command->DataInterface, command->Alternate, &isdn ) ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}

		if ( iso_info )
		{
			if ( ( command->Request != EPADR_Dir_In ) && ( command->Request != EPADR_Dir_Out ) )
			{
				return ( USB2_CDC_BAD_ARGUMENT );
			}

			endpoint = ( command->Request == EPADR_Dir_In ) ? &isdn.In : &isdn.Out;

			if ( endpoint->Type != EPATT_Type_Isochronous )
			{
				return ( USB2_CDC_UNSUPPORTED );
			}

			if ( request->Length < USB2_CDC_ISO_INFO_SIZE )
			{
				request->Actual = USB2_CDC_ISO_INFO_SIZE;

				return ( USB2_CDC_SHORT_BUFFER );
			}

			request->Data[0] = endpoint->Stride;
			request->Data[1] = endpoint->Stride >> 8;
			request->Data[2] = endpoint->Capacity;
			request->Data[3] = endpoint->Capacity >> 8;
			request->Actual = USB2_CDC_ISO_INFO_SIZE;

			return ( USB2_CDC_OK );
		}

		isdn_endpoints = &isdn;
		endpoint = read ? &isdn.In : &isdn.Out;
		type = iso ? EPATT_Type_Isochronous : EPATT_Type_Bulk;

		if ( duplex )
		{
			active = isdn;

			if ( split )
			{
				if ( ( atm ) || ( command->DataInterface == out_number ) ||
					( ! CDC_HasMember( cdc, out_number ) ) ||
					( ! CDC_ISDNEndpoints( cdc, out_number, out_alternate, &second ) ) )
				{
					return ( USB2_CDC_BAD_ARGUMENT );
				}

				for ( terminal = 1; terminal < 256; terminal++ )
				{
					if ( ( cdc->ISDN.Entities[terminal] == CDC_ISDN_USB_TERMINAL ) &&
						( cdc->ISDN.TerminalIn[terminal] == command->DataInterface ) &&
						( cdc->ISDN.TerminalOut[terminal] == out_number ) )
					{
						break;
					}
				}

				if ( terminal == 256 )
				{
					return ( USB2_CDC_BAD_ARGUMENT );
				}

				active.Out = second.Out;
			}

			if ( ( ( framed_iso ) && ( ! active.In.SinglePacket ) ) ||
				( ( use_in ) && ( active.In.Type != EPATT_Type_Isochronous ) ) ||
				( ( use_out ) && ( active.Out.Type != EPATT_Type_Isochronous ) ) ||
				( ( use_in ) && ( use_out ) && ( active.In.Period != active.Out.Period ) ) )
			{
				return ( USB2_CDC_UNSUPPORTED );
			}

			if ( stream )
			{
				endpoint = use_in ? &active.In : &active.Out;

				if ( ! CDC_ISOValid( NULL, command->Value, endpoint, TRUE ) )
				{
					return ( USB2_CDC_BAD_ARGUMENT );
				}

				continuation.MaxBatchPackets = 0;
				continuation.MinBatchUsecs = 0;

				limit_size = cdc->USB->USB2_Attr_Get( cdc->Info.FunctionID, USB2Tag_Attr_ISOContinuation,
					&continuation, sizeof( continuation ) );

				if ( ( ( limit_size != sizeof( continuation ) ) && ( limit_size != 8 ) ) ||
					( ( use_in ) && ( active.In.Capacity > continuation.MaxInCapacity ) ) ||
					( ( use_out ) && ( active.Out.Capacity > continuation.MaxOutCapacity ) ) ||
					( endpoint->Period > continuation.MaxPairUsecs / 2 ) )
				{
					return ( USB2_CDC_UNSUPPORTED );
				}

				batch_usecs = command->Value * endpoint->Period;

				if ( ( batch_usecs < continuation.MinBatchUsecs ) ||
					( batch_usecs > continuation.MaxPairUsecs / 2 ) ||
					( ( continuation.MaxBatchPackets ) && ( command->Value > continuation.MaxBatchPackets ) ) )
				{
					return ( USB2_CDC_BAD_ARGUMENT );
				}
			}
			else if ( ! CDC_ISODuplexValid( request, &isdn ) )
			{
				return ( USB2_CDC_BAD_ARGUMENT );
			}
		}
		else if ( ( command->Operation != USB2_CDC_ACTIVATE ) && ( endpoint->Type != type ) &&
			( ( ! atm ) || ( iso ) || ( endpoint->Type != EPATT_Type_Isochronous ) ) )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		if ( ( iso ) && ( ( request->Length != (U32) command->Value * ( 2 + endpoint->Stride ) ) ||
			( ! CDC_ISOValid( request->Data, command->Value, endpoint, read ) ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}

	}

	if ( cdc->Info.SubClass == 0x05 )
	{
		if ( cdc->CAPIOutOfSync )
		{
			return ( USB2_CDC_IO_ERROR );
		}

		if ( ( ! CDC_HasMember( cdc, command->DataInterface ) ) ||
			( ! CDC_CAPIMember( cdc, command->DataInterface, command->Alternate ) ) ||
			( ( command->Operation == USB2_CDC_SEND ) && ( ! CDC_ValidCAPIMessage( request->Data, request->Length ) ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}
	}
	else if ( cdc->Info.SubClass == 0x0b )
	{
		if ( ( ! CDC_HasMember( cdc, command->DataInterface ) ) ||
			( ! CDC_OBEXMember( cdc, command->DataInterface, command->Alternate ) ) )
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
	else if ( atm )
	{
		if ( command->Operation == USB2_CDC_ACTIVATE )
		{
			channel = cdc->Channels;

			if ( ( channel ) && ( channel->Number != command->DataInterface ) && ( ! CDC_Idle( cdc ) ) )
			{
				return ( USB2_CDC_IO_ERROR );
			}
		}
		else
		{
			channel = cdc->Channels;

			if ( ( ! cdc->ATMFormat ) || ( ! channel ) || ( channel->Closing ) || ( channel->Number != command->DataInterface ) ||
				( channel->Alternate != command->Alternate ) )
			{
				return ( USB2_CDC_UNSUPPORTED );
			}

			if ( command->Operation == USB2_CDC_RECEIVE )
			{
				if ( endpoint->Type == EPATT_Type_Isochronous )
				{
					return ( CDC_ReadATMISO( cdc, channel, request, endpoint ) );
				}

				return ( CDC_ReadATM( cdc, channel, request ) );
			}

			if ( ( command->Operation == USB2_CDC_SEND ) && ( ! CDC_ATMValidData( cdc, request->Data, request->Length ) ) )
			{
				return ( USB2_CDC_BAD_ARGUMENT );
			}

			if ( ( command->Operation == USB2_CDC_SEND ) && ( endpoint->Type == EPATT_Type_Isochronous ) )
			{
				return ( CDC_SendATMISO( cdc, channel, request, endpoint ) );
			}

			if ( ( ( channel->ATMISORecord ) ||
				( ( ! framed_iso ) && ( channel->ATMISOStream ) ) ||
				( ( framed_iso ) && ( channel->ATMISORaw ) && ( ! channel->ATMISOStream ) ) ) &&
				( ( ( iso ) && ( read ) ) || ( ( duplex ) && ( use_in ) ) ) )
			{
				return ( USB2_CDC_BUSY );
			}
		}
	}
	else if ( cdc->Info.SubClass == 0x0a )
	{
		if ( ! CDC_MDLMBulkEndpoints( cdc, command->DataInterface, command->Alternate, &isdn ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}

		endpoint = read ? &isdn.In : &isdn.Out;

		if ( ( command->Operation != USB2_CDC_ACTIVATE ) && ( ! endpoint->Type ) )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		isdn_endpoints = &isdn;
	}

	channel = GetChannel( cdc, command->DataInterface, command->Alternate, isdn_endpoints, &opened );

	if ( ! channel )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	if ( channel->ISDNWrapperFault )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	if ( command->Operation == USB2_CDC_ACTIVATE )
	{
		return ( USB2_CDC_OK );
	}

	if ( stream )
	{
		out_channel = channel;

		if ( split )
		{
			out_channel = GetChannel( cdc, out_number, out_alternate, &second, NULL );

			if ( ! out_channel )
			{
				if ( opened )
				{
					for ( link = &cdc->Channels; *link; link = &( *link )->Next )
					{
						if ( *link == channel )
						{
							CloseChannel( cdc, link );
							break;
						}
					}
				}

				return ( USB2_CDC_IO_ERROR );
			}
		}

		stream_channel.In = use_in ? channel->In : NULL;
		stream_channel.Out = use_out ? out_channel->Out : NULL;
		stream_channel.ATMISORaw = channel->ATMISORaw;

		error = CDC_ISOStream( cdc, &stream_channel, request, &active );

		channel->ATMISORaw = stream_channel.ATMISORaw;

		if ( ( framed_iso ) && ( stream_channel.ATMISORaw ) )
		{
			channel->ATMISOStream = TRUE;
		}

		return ( error );
	}

	if ( duplex )
	{
		return ( CDC_ISODuplex( cdc, channel, request, &isdn ) );
	}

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

	if ( iso )
	{
		if ( ( atm ) && ( read ) )
		{
			channel->ATMISORaw = TRUE;
		}

		return ( CDC_ISOData( resource, request, endpoint ) );
	}

	if ( ( read ) && ( cdc->Info.SubClass == 4 ) )
	{
		if ( ( channel->ISDNReadMode ) && ( channel->ISDNReadMode != ( wrapper ? 2 : 1 ) ) )
		{
			return ( USB2_CDC_BUSY );
		}

		channel->ISDNReadMode = wrapper ? 2 : 1;

		if ( wrapper )
		{
			return ( CDC_ReadWrapper( cdc, channel, request ) );
		}
	}

	io = resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = request->Data;
	io->io_Length = request->Length;
	io->io_TimeOut = CDC_TIMEOUT;
	io->io_AllowShortPackets = read;
	io->io_AddZeroPackets = ( ! read ) && ( atm );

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
		else if ( wrapper )
		{
			channel->ISDNWrapperFault = TRUE;
		}
		else if ( atm )
		{
			CDC_Idle( cdc );
		}

		return ( USB2_CDC_IO_ERROR );
	}

	request->Actual = io->io_Actual;

	return ( USB2_CDC_OK );
}

// --
