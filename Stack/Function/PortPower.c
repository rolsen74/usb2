
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

static SEC_CODE S32
OwnsIdleFunction( struct USBBase *usbbase, struct RealFunctionNode *fn, const struct RealRegister *reg )
{
	const struct USB2_InterfaceGroup *group;
	const struct USB2_InterfaceHeader *ih;
	const struct USB2_Node *node;
	const struct RealRequest *io;

	if ( ( fn->fkt_ActiveIOReq ) || ( ! fn->fkt_Config_Active ) )
	{
		return ( FALSE );
	}

	for( group = fn->fkt_Config_Active->cfg_InterfaceGroups.uh_Head; group; group = Node_Next( group ) )
	{
		for( ih = group->ig_Group.uh_Head; ih; ih = Node_Next( ih ) )
		{
			if ( ( ih->ih_Changing ) || ( ( ih->ih_Owner != reg ) && ( fn->fkt_Owner != reg ) ) )
			{
				return ( FALSE );
			}
		}
	}

	for( node = usbbase->usb_IORequests.uh_Head; node; node = Node_Next( node ) )
	{
		io = node->un_Data;

		if ( ( io->req_Function == fn ) && ( io->req_PublicStat != IORS_User ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

SEC_CODE void
USB2_PortPower( struct USBBase *usbbase, USB2_ID id, struct USB2_PortPower *power )
{
	struct USB2_PortPowerRequest request;
	struct USB2_MsgPort reply;
	struct RealRegister *reg;
	struct RealRegister *hub;
	struct RealFunctionNode *fn;
	struct RealFunctionNode *parent;
	struct USB2_InterfaceHeader *ih;
	struct USB2_HCDNode *hn;
	struct Task *task;

	S32 sent;

	power->Result = USB2Err_Stack_InvalidStructure;
	power->State = 0;
	reg = (PTR) power->Registration;

	if ( ( power->Operation > USB2_PORT_POWER_RESUME ) ||
		( power->Flags & ~USB2_PORT_POWER_ARM_WAKE ) ||
		( ( power->Flags ) && ( power->Operation != USB2_PORT_POWER_SUSPEND ) ) ||
		( REGISTER_LOCK( reg ) != LSTAT_Okay ) )
	{
		return;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	ih = reg->reg_Interface;
	fn = reg->reg_Function;

	if ( ( fn ) && ( ih ) && ( ih->ih_Public.IFC_ID == id ) && ( ih->ih_Owner == reg ) )
	{
		power->State = fn->fkt_PowerState;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	MEM_SET( &reply, 0, sizeof( reply ) );

	if ( ! MSGPORT_INIT( &reply ) )
	{
		power->Result = USB2Err_Stack_NoMemory;

		REGISTER_UNLOCK( reg );

		return;
	}

	MEM_SET( &request, 0, sizeof( request ) );

	task = TASK_FIND();

	request.Notify.nm_Message.mn_Length = sizeof( request );
	request.Notify.nm_Message.mn_ReplyPort = &reply.ump_MsgPort;
	request.Notify.nm_Type = USBNT_Function;
	request.Notify.nm_Command = USBNC_PortPower;
	request.Operation = power->Operation;
	request.Flags = power->Flags;
	request.Result = USB2Err_Device_Detached;
	sent = FALSE;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	fn = reg->reg_Function;
	ih = reg->reg_Interface;
	parent = fn ? fn->fkt_Parent : NULL;
	hub = parent ? parent->fkt_Owner : NULL;

	if ( ( ! reg->reg_FreeMe ) && ( fn ) && ( ih ) && ( ih->ih_Owner == reg ) &&
		( ih->ih_Public.IFC_ID == id ) && ( parent ) && ( hub ) && ( ! hub->reg_FreeMe ) &&
		( ! fn->fkt_Detach ) && ( ! fn->fkt_FreeMe ) && ( ! parent->fkt_Detach ) && ( ! parent->fkt_FreeMe ) &&
		( fn->fkt_PortNr ) && ( hub->reg_Public.Stack_MsgPort ) && ( hub->reg_MsgPort.ump_MsgPort.mp_SigTask != task ) )
	{
		hn = fn->fkt_HCD;
		power->State = fn->fkt_PowerState;
		power->Result = USB2Err_Stack_UnknownCommand;

		if ( ( fn->fkt_Class != USBCLASS_HUB ) && ( ! fn->fkt_HUBDescriptor ) &&
			( ( ( fn->fkt_Speed < USBSPEED_Super ) &&
			    ( ( parent->fkt_Tier && parent->fkt_Speed < USBSPEED_Super ) ||
			      ( ! parent->fkt_Tier && hn->HCD_Functions.Port_Set_Suspend && hn->HCD_Functions.Port_Clr_Suspend ) ) ) ||
			  ( ( fn->fkt_Speed >= USBSPEED_Super ) && ( hn->hn_HCDType == HCDTYPE_XHCI ) &&
			    ( ! power->Flags ) ) ) )
		{
			if ( ( fn->fkt_PowerRequest ) || ( fn->fkt_DFUDetach ) || ( fn->fkt_PortRecovery ) ||
				( ( power->Operation == USB2_PORT_POWER_SUSPEND ) && ( ! OwnsIdleFunction( usbbase, fn, reg ) ) ) )
			{
				power->Result = USB2Err_Device_Nak;
			}
			else if ( ( power->Operation == USB2_PORT_POWER_STATUS ) &&
				( ! ( fn->fkt_PowerState & ( USB2_PORT_POWER_BLOCKED | USB2_PORT_POWER_WAKE_PENDING ) ) ) )
			{
				power->Result = USB2Err_NoError;
			}
			else if ( ( ! power->Flags ) || ( ( fn->fkt_Config_Active ) && ( fn->fkt_Config_Active->cfg_Descriptor ) &&
				( fn->fkt_Config_Active->cfg_Descriptor->Attributes & 0x20 ) ) )
			{
				request.Function = fn;
				request.Port = fn->fkt_PortNr;
				request.State = fn->fkt_PowerState;
				fn->fkt_PowerRequest = &request;
				sent = TRUE;

				MSGPORT_PUTMSG( &hub->reg_MsgPort, &request );
			}
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	if ( sent )
	{
		while( ! MSGPORT_GETMSG( &reply ) )
		{
			TASK_WAIT( reply.ump_Signal.sig_Signal_Mask );
		}

		power->State = request.State;
		power->Result = request.Result;
	}

	MSGPORT_FREE( &reply );

	REGISTER_UNLOCK( reg );
}

// --
