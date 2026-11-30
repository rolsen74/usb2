
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/UWB.h"
#include <dos/dos.h>

// --

S32
UWB_Check_Stop( struct UWBController *controller, U32 signals )
{
	struct USB2_NotifyMessage *message;

	if ( signals & SIGBREAKF_CTRL_C )
	{
		controller->Stopped = TRUE;
	}

	while ( ( message = (PTR) IExec->GetMsg( controller->Registration->Stack_MsgPort ) ) )
	{
		if ( message->nm_Command == USBNC_Detached )
		{
			controller->Stopped = TRUE;
		}

		IExec->ReplyMsg( (PTR) message );
	}

	return ( controller->Stopped );
}

// --

U32
UWB_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg )
{
	struct UWBController *controller;
	struct UWBDriver *base;
	const struct USB2_Interface_Desc *desc;
	struct USB2_EPResource *control;
	struct USB2IFace *usb;

	U32 signals;
	U32 mask;
	U32 result;

	if ( ( ! msg ) || ( ! msg->IUSB2 ) || ( ! msg->Interface ) || ( ! msg->InterfaceDescriptor ) )
	{
		return ( FALSE );
	}

	desc = msg->InterfaceDescriptor;

	if ( ( desc->InterfaceClass != USBCLASS_Wireless_Controller ) ||
		( desc->InterfaceSubClass != USB2_UWB_CLASS_SUBCLASS ) ||
		( desc->InterfaceProtocol != USB2_UWB_CLASS_PROTOCOL ) )
	{
		return ( FALSE );
	}

	base = (PTR) Self->Data.LibBase;
	usb = msg->IUSB2;
	result = FALSE;
	controller = IExec->AllocVecTags( sizeof( *controller ), AVT_Type, MEMF_SHARED, AVT_Clear, 0, TAG_END );

	if ( ! controller )
	{
		return ( FALSE );
	}

		controller->Info.VendorID = msg->VendorID;
	controller->Info.ProductID = msg->DeviceID;
	controller->Info.InterfaceNumber = desc->InterfaceNumber;

	controller->Registration = usb->USB2_Reg_RegisterTags( USB2Tag_Reg_DriverMessage, msg,
		USB2Tag_Reg_Title, "UWB Radio Controller", TAG_END );

	if ( ! controller->Registration )
	{
		goto bailout;
	}

	controller->Info.FunctionID = controller->Registration->FKT_ID;
	control = controller->Registration->Res_Control;

	if ( ( ! control ) || ( ! control->SetupData ) || ( ! control->IORequests ) || ( ! control->IORequests[0] ) )
	{
		goto bailout;
	}

	controller->Events = usb->USB2_EPRes_ObtainTags( controller->Registration,
		USB2Tag_EPRes_InterfaceNr, desc->InterfaceNumber,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_AllowShortPackets, TRUE, USB2Tag_EPRes_BufferSize, UWB_EVENT_BUFFER_SIZE,
		TAG_END );

	if ( ( ! controller->Events ) || ( ! controller->Events->Buffers ) || ( ! controller->Events->Buffers[0] ) ||
		( controller->Events->BufferSize < 11 ) || ( ! controller->Events->IORequests ) ||
		( ! controller->Events->IORequests[0] ) )
	{
		goto bailout;
	}

	UWB_Read_Info( controller );

	mask = controller->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	if ( ! UWB_Check_Stop( controller, signals ) )
	{
		IExec->ObtainSemaphore( &base->Lock );

		IExec->AddTail( &base->Controllers, &controller->Node );

		IExec->ReleaseSemaphore( &base->Lock );

		do
		{
			signals = IExec->Wait( mask );
		}
		while ( ! UWB_Check_Stop( controller, signals ) );

		IExec->ObtainSemaphore( &base->Lock );

		IExec->Remove( &controller->Node );

		IExec->ReleaseSemaphore( &base->Lock );
	}

	result = TRUE;

bailout:
	if ( controller->Registration )
	{
		usb->USB2_Reg_Unregister( controller->Registration );
	}

	IExec->FreeVec( controller );

	return ( result );
}

// --
