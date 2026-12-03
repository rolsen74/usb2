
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
			cdc->Stopped = TRUE;
		}

		IExec->ReplyMsg( (PTR) message );
	}

	return ( cdc->Stopped );
}

// --

static S32
ValidConfig( struct CDCInterface *cdc )
{
	const U8 *desc;

	switch ( cdc->Info.SubClass )
	{
		case 0x03:
		{
			return ( CDC_TelephoneConfig( cdc ) );
		}

		case 0x04:
		{
			return ( CDC_ISDNTopology( cdc->Config, cdc->ConfigSize, cdc->Info.InterfaceNumber, &cdc->ISDN ) );
		}

		case 0x05:
		{
			return ( CDC_CAPIConfig( cdc ) );
		}

		case 0x07:
		{
			return ( CDC_ATMConfig( cdc ) );
		}

		case 0x08:
		{
			desc = CDC_FindFunctional( cdc, 0x11, 5 );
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

	return ( ( desc ) && ( desc[3] == cdc->Info.InterfaceNumber ) );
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
