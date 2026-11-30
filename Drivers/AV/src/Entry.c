
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"
#include <dos/dos.h>

// --

S32
AV_CheckStop( struct AVFunction *av )
{
	struct USB2_NotifyMessage *message;

	if ( IExec->SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C )
	{
		av->Stopped = TRUE;
	}

	while ( ( message = (PTR) IExec->GetMsg( av->Registration->Stack_MsgPort ) ) )
	{
		if ( message->nm_Command == USBNC_Detached )
		{
			av->Stopped = TRUE;
		}

		IExec->ReplyMsg( (PTR) message );
	}

	return ( av->Stopped );
}

// --

U32
AV_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg )
{
	static const struct AVFunction empty;

	struct AVDriver *base;
	struct AVFunction av;
	struct AVRequest *request;
	const struct USB2_Interface_Desc *desc;

	U32 mask;

	if ( ( ! msg ) || ( ! msg->IUSB2 ) || ( ! msg->Interface ) || ( ! msg->InterfaceDescriptor ) )
	{
		return ( FALSE );
	}

	desc = msg->InterfaceDescriptor;

	if ( ( desc->InterfaceClass != USBCLASS_AV_Device ) || ( desc->InterfaceSubClass != USB2_AV_CONTROL_SUBCLASS ) ||
		( desc->InterfaceProtocol != USB2_AV_PROTOCOL_1_0 ) )
	{
		return ( FALSE );
	}

	base = (PTR) Self->Data.LibBase;

	IExec->CopyMem( &empty, &av, sizeof( av ) );

	av.USB = msg->IUSB2;
	av.Interface = msg->Interface;
	av.Info.VendorID = msg->VendorID;
	av.Info.ProductID = msg->DeviceID;
	av.Info.InterfaceNumber = desc->InterfaceNumber;

	av.Commands = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! av.Commands )
	{
		return ( FALSE );
	}

	av.Registration = av.USB->USB2_Reg_RegisterTags( USB2Tag_Reg_DriverMessage, msg,
		USB2Tag_Reg_Title, "USB Audio/Video Control", TAG_END );

	if ( ! av.Registration )
	{
		IExec->FreeSysObject( ASOT_PORT, av.Commands );

		return ( FALSE );
	}

	av.Info.FunctionID = av.Registration->FKT_ID;
	mask = av.Registration->Stack_MsgPortBit | ( 1UL << av.Commands->mp_SigBit ) | SIGBREAKF_CTRL_C;

	IExec->ObtainSemaphore( &base->Lock );

	IExec->AddTail( &base->Functions, &av.Node );

	IExec->ReleaseSemaphore( &base->Lock );

	while ( ! AV_CheckStop( &av ) )
	{
		request = (PTR) IExec->GetMsg( av.Commands );

		if ( request )
		{
			request->Result = request->Packets ? AV_ReadStream( &av, request ) : AV_Exchange( &av, request );

			IExec->ReplyMsg( &request->Message );
		}
		else
		{
			if ( IExec->Wait( mask ) & SIGBREAKF_CTRL_C )
			{
				av.Stopped = TRUE;
			}
		}
	}

	IExec->ObtainSemaphore( &base->Lock );

	IExec->Remove( &av.Node );

	IExec->ReleaseSemaphore( &base->Lock );

	while ( ( request = (PTR) IExec->GetMsg( av.Commands ) ) )
	{
		request->Result = USB2_AV_NO_FUNCTION;

		IExec->ReplyMsg( &request->Message );
	}

	AV_Close( &av );

	av.USB->USB2_Reg_Unregister( av.Registration );

	IExec->FreeSysObject( ASOT_PORT, av.Commands );

	return ( TRUE );
}

// --
