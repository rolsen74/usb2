
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

#define DFU_RUNTIME_PROTOCOL 1
#define DFU_WILL_DETACH 8

// --

// The registration and selected alternate are stable under the stack lock.
SEC_CODE static U16
DetachTimeout( const struct RealFunctionNode *fn, const struct USB2_InterfaceHeader *ih )
{
	const struct USB2_Interface_Desc *interface;

	const U8 *config;
	const U8 *desc;
	U32 offset;
	U32 length;
	S32 selected;
	U16 timeout;

	if ( ( ! ih->ih_Active ) || ( ih->ih_Changing ) || ( ! fn->fkt_Config_Desc_Buf ) )
	{
		return ( 0 );
	}

	interface = ih->ih_Active->in_Descriptor;

	if ( ( ! interface ) || ( interface->InterfaceClass != USBCLASS_Application_Specific ) ||
		( interface->InterfaceSubClass != 1 ) || ( interface->InterfaceProtocol != DFU_RUNTIME_PROTOCOL ) ||
		( interface->AlternateSetting ) || ( interface->NumEndPoints ) )
	{
		return ( 0 );
	}

	config = (const U8 *) fn->fkt_Config_Desc_Buf;
	selected = FALSE;
	timeout = 0;

	for ( offset = 0; offset + 2 <= fn->fkt_Config_Desc_Size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > fn->fkt_Config_Desc_Size - offset ) )
		{
			return ( 0 );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( selected )
			{
				break;
			}

			selected = ( length >= sizeof( *interface ) ) && ( desc[2] == ih->ih_Number ) &&
				( ! desc[3] ) && ( ! desc[4] ) && ( desc[5] == USBCLASS_Application_Specific ) &&
				( desc[6] == 1 ) && ( desc[7] == DFU_RUNTIME_PROTOCOL );
		}
		else if ( ( selected ) && ( desc[1] == 0x21 ) )
		{
			if ( ( timeout ) || ( length != 9 ) || ( desc[2] & DFU_WILL_DETACH ) ||
				( desc[8] != 1 ) || ( ( desc[7] != 0 ) && ( desc[7] != 0x10 ) ) )
			{
				return ( 0 );
			}

			timeout = desc[3] | ( (U16) desc[4] << 8 );

			if ( ! timeout )
			{
				return ( 0 );
			}
		}
	}

	return ( timeout );
}

// --

SEC_CODE void
USB2_DFUDetach( struct USBBase *usbbase, USB2_ID id, struct USB2_DFUDetach *detach )
{
	struct USB2_DFUDetachRequest request;
	struct USB2_MsgPort reply;
	struct RealRegister *reg;
	struct RealRegister *hub;
	struct RealFunctionNode *fn;
	struct USB2_InterfaceHeader *ih;
	struct Task *task;

	S32 sent;

	detach->FunctionID = 0;
	detach->Result = USB2_DFU_DETACH_UNSUPPORTED;
	reg = (PTR) detach->Registration;

	if ( REGISTER_LOCK( reg ) != LSTAT_Okay )
	{
		return;
	}

	MEM_SET( &reply, 0, sizeof( reply ) );

	if ( ! MSGPORT_INIT( &reply ) )
	{
		detach->Result = USB2_DFU_DETACH_BUSY;

		REGISTER_UNLOCK( reg );

		return;
	}

	MEM_SET( &request, 0, sizeof( request ) );

	task = TASK_FIND();

	request.Notify.nm_Message.mn_Length = sizeof( request );
	request.Notify.nm_Message.mn_ReplyPort = &reply.ump_MsgPort;
	request.Notify.nm_Type = USBNT_Function;
	request.Notify.nm_Command = USBNC_DFUDetach;
	request.Result = USB2_DFU_DETACH_GONE;
	sent = FALSE;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	fn = reg->reg_Function;
	ih = reg->reg_Interface;

	if ( ( ! reg->reg_FreeMe ) && ( fn ) && ( ih ) && ( ih->ih_Owner == reg ) &&
		( ih->ih_Public.IFC_ID == id ) && ( ! fn->fkt_Detach ) && ( ! fn->fkt_FreeMe ) &&
		( fn->fkt_Parent ) && ( fn->fkt_HUB_Data ) && ( fn->fkt_PortNr ) &&
		( fn->fkt_Speed < USBSPEED_Super ) )
	{
		hub = fn->fkt_Parent->fkt_Owner;

		if ( ( hub ) && ( ! hub->reg_FreeMe ) && ( hub->reg_Public.Stack_MsgPort ) &&
			( hub->reg_MsgPort.ump_MsgPort.mp_SigTask != task ) &&
			( ! fn->fkt_Parent->fkt_Detach ) && ( ! fn->fkt_Parent->fkt_FreeMe ) )
		{
			request.Timeout = DetachTimeout( fn, ih );

			if ( request.Timeout )
			{
				if ( ( fn->fkt_DFUDetach ) || ( fn->fkt_PortRecovery ) || ( fn->fkt_PowerRequest ) ||
					( fn->fkt_PowerState & USB2_PORT_POWER_BLOCKED ) )
				{
					detach->Result = USB2_DFU_DETACH_BUSY;
				}
				else
				{
					request.Function = fn;
					request.Port = fn->fkt_PortNr;
					request.Interface = ih->ih_Number;
					fn->fkt_DFUDetach = &request;
					sent = TRUE;

					MSGPORT_PUTMSG( &hub->reg_MsgPort, &request );
				}
			}
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	if ( sent )
	{
		while ( ! MSGPORT_GETMSG( &reply ) )
		{
			TASK_WAIT( reply.ump_Signal.sig_Signal_Mask );
		}

		SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

		fn->fkt_DFUDetach = NULL;

		SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

		detach->Result = request.Result;
		detach->FunctionID = request.FunctionID;
	}

	MSGPORT_FREE( &reply );

	REGISTER_UNLOCK( reg );
}

// --
