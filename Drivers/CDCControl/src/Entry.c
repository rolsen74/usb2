
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include <dos/dos.h>

// --

S32
CDC_CheckStop( struct CDCInterface *cdc )
{
	struct USB2_NotifyMessage *message;

	if ( IExec->SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C )
	{
		cdc->Stopped = TRUE;
	}

	while ( ( message = (PTR) IExec->GetMsg( cdc->Registration->Stack_MsgPort ) ) )
	{
		if ( message->nm_Command == USBNC_Detached )
		{
			cdc->Detached = TRUE;
			cdc->Stopped = TRUE;
		}

		IExec->ReplyMsg( (PTR) message );
	}

	return ( cdc->Stopped );
}

// --

static S32
ValidMembers( const struct CDCInterface *cdc, const U8 *members )
{
	const U8 *desc;

	U8 present[256];
	U32 offset;
	U32 length;
	U32 index;
	U8 number;
	S32 selected;
	S32 model;
	S32 obex;

	for( index = 0; index < sizeof( present ); index++ )
	{
		present[index] = FALSE;
	}

	selected = FALSE;
	model = FALSE;
	obex = FALSE;

	for( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				return ( FALSE );
			}

			selected = ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );

			if ( ( cdc->Info.SubClass == 0x08 ) && ( selected ) && ( desc[4] ) )
			{
				return ( FALSE );
			}

			if ( ( ! desc[3] ) &&
				( ( cdc->Info.SubClass != 0x0a ) || ( desc[5] == USBCLASS_CDC_Data ) ) )
			{
				present[desc[2]] = TRUE;
			}

			if ( ( cdc->Info.SubClass == 0x0b ) && ( desc[2] == members[4] ) && ( desc[3] ) &&
				( CDC_OBEXMember( cdc, desc[2], desc[3] ) ) )
			{
				obex = TRUE;
			}
		}
		else if ( selected )
		{
			if ( ( cdc->Info.SubClass == 0x08 ) && ( desc[1] == DSCTYPE_EndPoint ) )
			{
				return ( FALSE );
			}

			if ( ( cdc->Info.SubClass == 0x0a ) && ( desc[1] == 0x24 ) && ( length >= 3 ) )
			{
				if ( desc[2] == 0x12 )
				{
					if ( ( model ) || ( length != 21 ) )
					{
						return ( FALSE );
					}

					model = TRUE;
				}
				else if ( ( desc[2] == 0x13 ) && ( ( ! model ) || ( length < 4 ) ) )
				{
					return ( FALSE );
				}
			}
		}
	}

	if ( ( offset != cdc->ConfigSize ) || ( ( cdc->Info.SubClass == 0x0b ) && ( ! obex ) ) )
	{
		return ( FALSE );
	}

	for( index = 4; index < members[0]; index++ )
	{
		number = members[index];

		if ( ( number == cdc->Info.InterfaceNumber ) || ( ! present[number] ) )
		{
			return ( FALSE );
		}

		present[number] = FALSE;
	}

	return ( TRUE );
}

// --

static S32
ValidConfig( struct CDCInterface *cdc )
{
	const U8 *desc;
	U16 endpoint;

	switch ( cdc->Info.SubClass )
	{
		case 0x01:
		{
			endpoint = 0;

			return ( CDC_NoticeEndpoint( cdc, &endpoint, FALSE, FALSE ) >= 0 );
		}

		case 0x03:
		{
			return ( CDC_TelephoneConfig( cdc ) );
		}

		case 0x04:
		{
			return ( ( CDC_ISDNTopology( cdc->Config, cdc->ConfigSize, cdc->Info.InterfaceNumber, &cdc->ISDN ) ) &&
				( CDC_DataMembers( cdc, cdc->DataMembers ) ) );
		}

		case 0x05:
		{
			return ( ( CDC_CAPIConfig( cdc ) ) && ( CDC_DataMembers( cdc, cdc->DataMembers ) ) );
		}

		case 0x07:
		{
			return ( ( CDC_ATMConfig( cdc ) ) && ( CDC_DataMembers( cdc, cdc->DataMembers ) ) );
		}

		case 0x08:
		{
			desc = CDC_FindFunctional( cdc, 0x11, 5 );

			if ( ( desc ) && ( desc[0] != 5 ) )
			{
				return ( FALSE );
			}

			break;
		}

		case 0x09:
		{
			return ( CDC_ManagementConfig( cdc ) );
		}

		case 0x0a:
		{
			desc = CDC_FindFunctional( cdc, 0x12, 21 );

			if ( ( desc ) && ( desc[0] != 21 ) )
			{
				return ( FALSE );
			}

			break;
		}

		case 0x0b:
		{
			desc = CDC_FindFunctional( cdc, 0x15, 5 );
			break;
		}

		default:
		{
			return ( TRUE );
		}
	}

	if ( ! desc )
	{
		return ( FALSE );
	}

	desc = CDC_FindFunctional( cdc, 0x06, 5 );

	if ( ( ! desc ) || ( desc[3] != cdc->Info.InterfaceNumber ) || ( ! ValidMembers( cdc, desc ) ) )
	{
		return ( FALSE );
	}

	return ( ( cdc->Info.SubClass == 0x08 ) || ( CDC_DataMembers( cdc, cdc->DataMembers ) ) );
}

// --

U32
CDC_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg )
{
	static const struct CDCInterface empty;

	struct CDCDriver *base;
	struct CDCInterface cdc;
	struct CDCRequest *request;
	const struct USB2_Interface_Desc *desc;

	const char *title;
	U32 mask;
	U32 endpoint;

	if ( ( ! msg ) || ( ! msg->IUSB2 ) || ( ! msg->Interface ) || ( ! msg->InterfaceDescriptor ) )
	{
		return ( FALSE );
	}

	desc = msg->InterfaceDescriptor;

	title = CDC_Title( desc->InterfaceSubClass );

	if ( ( desc->InterfaceClass != USBCLASS_CDC_Control ) || ( ! title ) )
	{
		return ( FALSE );
	}

	base = (PTR) Self->Data.LibBase;

	IExec->CopyMem( &empty, &cdc, sizeof( cdc ) );

	cdc.USB = msg->IUSB2;
	cdc.Info.VendorID = msg->VendorID;
	cdc.Info.ProductID = msg->DeviceID;
	cdc.Info.InterfaceNumber = desc->InterfaceNumber;
	cdc.Info.SubClass = desc->InterfaceSubClass;
	cdc.Info.Protocol = desc->InterfaceProtocol;

	cdc.Commands = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! cdc.Commands )
	{
		return ( FALSE );
	}

	cdc.Registration = cdc.USB->USB2_Reg_RegisterTags( USB2Tag_Reg_DriverMessage, msg,
		USB2Tag_Reg_Title, title, TAG_END );

	if ( ! cdc.Registration )
	{
		IExec->FreeSysObject( ASOT_PORT, cdc.Commands );

		return ( FALSE );
	}

	cdc.Info.FunctionID = cdc.Registration->FKT_ID;

	CDC_LoadConfig( &cdc );

	if ( ! ValidConfig( &cdc ) )
	{
		cdc.USB->USB2_Reg_Unregister( cdc.Registration );

		IExec->FreeVec( cdc.Config );

		IExec->FreeSysObject( ASOT_PORT, cdc.Commands );

		return ( FALSE );
	}

	mask = cdc.Registration->Stack_MsgPortBit | ( 1UL << cdc.Commands->mp_SigBit ) | SIGBREAKF_CTRL_C;

	IExec->ObtainSemaphore( &base->Lock );

	IExec->AddTail( &base->Devices, &cdc.Node );

	IExec->ReleaseSemaphore( &base->Lock );

	while ( ! CDC_CheckStop( &cdc ) )
	{
		request = (PTR) IExec->GetMsg( cdc.Commands );

		if ( request )
		{
			request->Result = CDC_Execute( &cdc, request );

			IExec->ReplyMsg( &request->Message );
		}
		else
		{
			if ( IExec->Wait( mask ) & SIGBREAKF_CTRL_C )
			{
				cdc.Stopped = TRUE;
			}
		}
	}

	IExec->ObtainSemaphore( &base->Lock );

	IExec->Remove( &cdc.Node );

	IExec->ReleaseSemaphore( &base->Lock );

	while ( ( request = (PTR) IExec->GetMsg( cdc.Commands ) ) )
	{
		request->Result = USB2_CDC_NO_FUNCTION;

		IExec->ReplyMsg( &request->Message );
	}

	CDC_Idle( &cdc );

	cdc.USB->USB2_Reg_Unregister( cdc.Registration );

	while ( cdc.Channels )
	{
		struct CDCChannel *channel;

		channel = cdc.Channels;
		cdc.Channels = channel->Next;

		IExec->FreeVec( channel );
	}

	if ( cdc.Config )
	{
		IExec->FreeVec( cdc.Config );
	}

	for ( endpoint = 1; endpoint < CDC_NOTICE_ENDPOINTS; endpoint++ )
	{
		if ( cdc.Notices[endpoint].Data )
		{
			IExec->FreeVec( cdc.Notices[endpoint].Data );
		}
	}

	IExec->FreeSysObject( ASOT_PORT, cdc.Commands );

	return ( TRUE );
}

// --
