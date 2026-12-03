
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static S32
DiscoverEndpoints( struct USB_Struct *us )
{
	struct USB2_Config_Desc *config;
	struct USB2_EndPoint_Desc *ep;

	const U8 *start;
	const U8 *next;
	const U8 *end;
	U32 type;
	U32 address;

	config = (PTR) us->us_StartMsg->ConfigDescriptors;

	if ( ! config )
	{
		return ( FALSE );
	}

	start = (PTR) config;
	end = start + LE_SWAP16( config->TotalLength );
	next = (PTR) us->us_StartMsg->InterfaceDescriptor;

	if ( ( next < start ) || ( next >= end ) || ( next[0] < sizeof( struct USB2_Interface_Desc ) ) ||
		( end - next < next[0] ) )
	{
		return ( FALSE );
	}

	next += next[0];

	while ( end - next >= 2 )
	{
		if ( ( next[0] < 2 ) || ( next[0] > end - next ) || ( next[1] == DSCTYPE_Interface ) )
		{
			break;
		}

		if ( ( next[1] == DSCTYPE_EndPoint ) && ( next[0] >= sizeof( *ep ) ) )
		{
			ep = (PTR) next;
			address = ep->EndPointAddress;
			type = ep->Attributes & EPATT_Type_Mask;

			if ( EPADR_Dir_Number( address ) )
			{
				if ( type == EPATT_Type_Bulk )
				{
					if ( ( address & EPADR_Dir_In ) && ( ! us->us_BulkInAddress ) )
					{
						us->us_BulkInAddress = address;
					}
					else if ( ( ! ( address & EPADR_Dir_In ) ) && ( ! us->us_BulkOutAddress ) )
					{
						us->us_BulkOutAddress = address;
					}
				}
				else if ( ( type == EPATT_Type_Interrupt ) && ( address & EPADR_Dir_In ) && ( ! us->us_EventAddress ) )
				{
					us->us_EventAddress = address;
				}
			}
		}

		next += next[0];
	}

	return ( ( us->us_BulkInAddress ) && ( us->us_BulkOutAddress ) );
}

// --

U32
_usb_Init( struct USB_Struct *us )
{
	struct CommandMessage request;
	struct USB2IFace *usb;

	U32 interface;

	usb = us->us_StartMsg->IUSB2;
	interface = us->us_StartMsg->InterfaceDescriptor->InterfaceNumber;

	if ( ! DiscoverEndpoints( us ) )
	{
		return ( FALSE );
	}

	InitSemaphore( & us->us_CameraNode.cin_Gate );

	us->us_CmdMsgPort = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! us->us_CmdMsgPort )
	{
		return ( FALSE );
	}

	us->us_Register = usb->USB2_Reg_RegisterTags(
		USB2Tag_Reg_DriverMessage, us->us_StartMsg,
		USB2Tag_Reg_Title, "PTP / MTP",
		TAG_END );

	if ( ! us->us_Register )
	{
		return ( FALSE );
	}

	if ( us->us_StartMsg->InterfaceDescriptor->InterfaceClass != USBCLASS_Image )
	{
		if ( ( ! us->us_EventAddress ) || ( ! _usb_MTP_Interface( us ) ) )
		{
			return ( FALSE );
		}

		us->us_CameraNode.cin_MTP = TRUE;
	}

	us->us_Res_BulkIn = usb->USB2_EPRes_ObtainTags( us->us_Register,
		USB2Tag_EPRes_InterfaceNr, interface,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize_16,
		USB2Tag_EPRes_AllowShortPackets, TRUE,
		USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_EndPointNr, us->us_BulkInAddress,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
		TAG_END );

	if ( ! us->us_Res_BulkIn )
	{
		return ( FALSE );
	}

	us->us_Res_BulkOut = usb->USB2_EPRes_ObtainTags( us->us_Register,
		USB2Tag_EPRes_InterfaceNr, interface,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize_16,
		USB2Tag_EPRes_EPDirection, EPADR_Dir_Out,
		USB2Tag_EPRes_EndPointNr, us->us_BulkOutAddress,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
		TAG_END );

	if ( ! us->us_Res_BulkOut )
	{
		return ( FALSE );
	}

	if ( us->us_EventAddress )
	{
		us->us_Res_Events = usb->USB2_EPRes_ObtainTags( us->us_Register,
			USB2Tag_EPRes_InterfaceNr, interface,
			USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize,
			USB2Tag_EPRes_AllowShortPackets, TRUE,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
			USB2Tag_EPRes_EndPointNr, us->us_EventAddress,
			USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
			TAG_END );
	}

	memset( & request, 0, sizeof( request ) );

	request.cm_Operation = PTP_Open_Session;
	request.cm_ParameterCount = 1;
	request.cm_Parameters[0] = 1;
	us->us_Running = TRUE;

	_usb_Transaction( us, & request );

	if ( request.cm_Error )
	{
		return ( FALSE );
	}

	us->us_Session = TRUE;
	us->us_TransactionID = 1;

	_usb_Query_Device_Info( us );

	if ( us->us_TransportFailed )
	{
		return ( FALSE );
	}

	us->us_CameraNode.cin_ID = us->us_Register->FKT_ID;
	us->us_CameraNode.cin_MsgPort = us->us_CmdMsgPort;
	us->us_CameraNode.cin_Apple = ( us->us_StartMsg->VendorID == 0x05ac );

	return ( TRUE );
}

// --
