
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

static S32
OpenClock( struct UWBController *controller )
{
	struct TimeRequest *request;

	controller->ClockPort = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! controller->ClockPort )
	{
		return ( FALSE );
	}

	request = IExec->AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ),
		ASOIOR_ReplyPort, controller->ClockPort, TAG_END );

	controller->ClockRequest = request;

	if ( ! request )
	{
		return ( FALSE );
	}

	if ( IExec->OpenDevice( "timer.device", UNIT_MICROHZ, (PTR) request, 0 ) )
	{
		request->Request.io_Device = NULL;

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static void
CloseClock( struct UWBController *controller )
{
	struct TimeRequest *request;

	request = controller->ClockRequest;

	if ( request )
	{
		if ( request->Request.io_Device )
		{
			IExec->CloseDevice( (PTR) request );
		}

		IExec->FreeSysObject( ASOT_IOREQUEST, request );
	}

	if ( controller->ClockPort )
	{
		IExec->FreeSysObject( ASOT_PORT, controller->ClockPort );
	}
}

// --

static void
Run( struct UWBController *controller )
{
	struct UWBDriver *base;
	struct UWBRequest *request;

	U32 signals;
	U32 mask;

	base = controller->Base;
	mask = controller->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C |
		controller->Events->MsgPortBit | ( 1UL << controller->Commands->mp_SigBit );
	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	if ( UWB_Check_Stop( controller, signals ) )
	{
		return;
	}

	IExec->ObtainSemaphore( &base->Lock );

	IExec->AddTail( &base->Controllers, &controller->Node );

	IExec->ReleaseSemaphore( &base->Lock );

	while ( ! controller->Stopped )
	{
		UWB_PollEvents( controller, NULL, NULL );

		if ( controller->Stopped )
		{
			break;
		}

		UWB_RecoverEvents( controller );

		UWB_StartEvents( controller );

		request = (PTR) IExec->GetMsg( controller->Commands );

		if ( request )
		{
			UWB_Exchange( controller, request );

			IExec->ReplyMsg( &request->Message );

			signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );
		}
		else if ( ! controller->EventStall )
		{
			signals = IExec->Wait( mask );
		}
		else
		{
			signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );
		}

		UWB_Check_Stop( controller, signals );
	}

	IExec->ObtainSemaphore( &base->Lock );

	IExec->Remove( &controller->Node );

	IExec->ReleaseSemaphore( &base->Lock );

	while ( ( request = (PTR) IExec->GetMsg( controller->Commands ) ) )
	{
		request->Result = USB2_UWB_DETACHED;

		IExec->ReplyMsg( &request->Message );
	}
}

// --

static S32
OpenEvents( struct UWBController *controller, struct USB2_DriverMessage *msg )
{
	const U8 *descriptor;

	U32 size;
	U32 length;
	U32 alternate;
	U8 endpoints[256];
	S32 matched;

	descriptor = (PTR) msg->ConfigDescriptors;
	matched = FALSE;

	for ( alternate = 0; alternate < sizeof( endpoints ); alternate++ )
	{
		endpoints[alternate] = 0;
	}

	alternate = 0;

	if ( ( ! descriptor ) ||
		( controller->USB->USB2_Attr_Get( controller->Registration->FKT_ID,
			USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) ) )
	{
		return ( FALSE );
	}

	while ( size >= 2 )
	{
		length = descriptor[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			return ( FALSE );
		}

		if ( descriptor[1] == DSCTYPE_Interface )
		{
			matched = ( length >= 9 ) && ( descriptor[2] == controller->Info.InterfaceNumber ) &&
				( descriptor[5] == USBCLASS_Wireless_Controller ) &&
				( descriptor[6] == USB2_UWB_CLASS_SUBCLASS ) && ( descriptor[7] == USB2_UWB_CLASS_PROTOCOL );

			if ( matched )
			{
				alternate = descriptor[3];
			}
		}
		else if ( ( matched ) && ( length >= 7 ) && ( descriptor[1] == DSCTYPE_EndPoint ) &&
			( descriptor[2] & EPADR_Dir_In ) && ( EPADR_Dir_Number( descriptor[2] ) ) &&
			( ( descriptor[3] & EPATT_Type_Mask ) == EPATT_Type_Interrupt ) &&
			( descriptor[4] || ( descriptor[5] & 7 ) ) && ( ! endpoints[alternate] ) )
		{
			endpoints[alternate] = descriptor[2];
		}

		descriptor += length;
		size -= length;
	}

	if ( size )
	{
		return ( FALSE );
	}

	for ( alternate = 0; alternate < sizeof( endpoints ); alternate++ )
	{
		if ( ( ! endpoints[alternate] ) ||
			( ! controller->USB->USB2_Ifc_SetAlt( controller->Registration, msg->Interface, alternate ) ) )
		{
			continue;
		}

		controller->Events = controller->USB->USB2_EPRes_ObtainTags( controller->Registration,
			USB2Tag_EPRes_InterfaceNr, controller->Info.InterfaceNumber, USB2Tag_EPRes_EndPointNr, endpoints[alternate],
			USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_AllowShortPackets, TRUE,
			USB2Tag_EPRes_BufferSize, UWB_EVENT_BUFFER_SIZE, TAG_END );

		if ( controller->Events )
		{
			if ( ( controller->Events->EndPointMax ) && ( controller->Events->Buffers ) &&
				( controller->Events->Buffers[0] ) && ( controller->Events->BufferSize >= 11 ) &&
				( controller->Events->IORequests ) && ( controller->Events->IORequests[0] ) )
			{
				return ( TRUE );
			}

			controller->USB->USB2_EPRes_Release( controller->Events );

			controller->Events = NULL;
		}
	}

	return ( FALSE );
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

	controller->Base = base;
	controller->USB = usb;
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

	if ( ! OpenEvents( controller, msg ) )
	{
		goto bailout;
	}

	controller->Commands = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ( ! controller->Commands ) || ( ! OpenClock( controller ) ) )
	{
		goto bailout;
	}

	UWB_Read_Info( controller );

	Run( controller );

	UWB_StopEvents( controller );

	result = TRUE;

bailout:
	CloseClock( controller );

	if ( controller->Commands )
	{
		IExec->FreeSysObject( ASOT_PORT, controller->Commands );
	}

	if ( controller->Registration )
	{
		usb->USB2_Reg_Unregister( controller->Registration );
	}

	IExec->FreeVec( controller );

	return ( result );
}

// --
