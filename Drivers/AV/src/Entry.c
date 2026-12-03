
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
			av->Detached = TRUE;
		}

		IExec->ReplyMsg( (PTR) message );
	}

	return ( av->Stopped );
}

// --

void
AV_ProcessRequests( struct AVFunction *av )
{
	struct AVRequest *request;

	while ( ( ! AV_CheckStop( av ) ) && ( request = (PTR) IExec->GetMsg( av->Commands ) ) )
	{
		if ( AV_Cancelled( request ) )
		{
			request->Result = USB2_AV_CANCELLED;
		}
		else
		{
			switch ( request->Operation )
			{
				case AV_GET_EVENT:
					request->Result = AV_DequeueEvent( av, request );
					break;

				case AV_STREAM_INFO:
					request->Result = AV_DescribeStream( av, request );
					break;

				case AV_CAPTURE:
				case AV_PLAYBACK:
					if ( av->Streaming )
					{
						request->Result = USB2_AV_BUSY;
					}
					else
					{
						av->Streaming = TRUE;

						request->Result = AV_ReadStream( av, request );

						av->Streaming = FALSE;
					}
					break;

				default:
					request->Result = av->StreamIO ? USB2_AV_BUSY : AV_Exchange( av, request );
					break;
			}
		}

		IExec->ReplyMsg( &request->Message );

		// In the isochronous wait path, return after each command.
		if ( av->Streaming )
		{
			break;
		}
	}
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

	S32 legacy;

	if ( ( ! msg ) || ( ! msg->IUSB2 ) || ( ! msg->Interface ) || ( ! msg->InterfaceDescriptor ) )
	{
		return ( FALSE );
	}

	desc = msg->InterfaceDescriptor;

	legacy = ( ! desc->InterfaceSubClass ) && ( ! desc->InterfaceProtocol );

	if ( ( desc->InterfaceClass != USBCLASS_AV_Device ) ||
		( ( ! legacy ) && ( ( desc->InterfaceSubClass != USB2_AV_CONTROL_SUBCLASS ) ||
			( desc->InterfaceProtocol != USB2_AV_PROTOCOL_1_0 ) ) ) )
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
	av.Info.FunctionID = av.Interface->FKT_ID;
	av.LegacyProfile = legacy;

	if ( ( ! AV_Identify( &av ) ) ||
		( av.USB->USB2_Attr_Get( av.Info.FunctionID, USB2Tag_Attr_Speed, &av.Speed, sizeof( av.Speed ) ) != sizeof( av.Speed ) ) )
	{
		return ( FALSE );
	}

	IExec->NewList( &av.Events );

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

	if ( ! AV_StartClock( &av ) )
	{
		AV_StopClock( &av );

		av.USB->USB2_Reg_Unregister( av.Registration );

		IExec->FreeSysObject( ASOT_PORT, av.Commands );

		return ( FALSE );
	}

	IExec->ObtainSemaphore( &base->Lock );

	IExec->AddTail( &base->Functions, &av.Node );

	IExec->ReleaseSemaphore( &base->Lock );

	while ( ! AV_CheckStop( &av ) )
	{
		if ( ! AV_ServiceControl( &av ) )
		{
			AV_Close( &av );
		}

		AV_ProcessRequests( &av );

		if ( ! av.Stopped )
		{
			av.Stopped = ( IExec->Wait( AV_ServiceMask( &av ) ) & SIGBREAKF_CTRL_C ) != 0;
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

	AV_StopClock( &av );

	av.USB->USB2_Reg_Unregister( av.Registration );

	IExec->FreeSysObject( ASOT_PORT, av.Commands );

	return ( TRUE );
}

// --
