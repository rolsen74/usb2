
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HUB.h"

// --

static S32
ChildPresent( struct USBBase *usbbase, struct intern *in, const struct USB2_DFUDetachRequest *request )
{
	struct RealFunctionNode *fn;

	S32 present;

	fn = request->Function;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	present = ( in->PortFunctions[request->Port] == fn ) && ( fn->fkt_Parent == in->Function ) &&
		( fn->fkt_DFUDetach == request ) && ( fn->fkt_HUB_Data == in->HUB_ID ) &&
		( ! fn->fkt_Detach ) && ( ! fn->fkt_FreeMe ) && ( ! fn->fkt_PortRecovery ) &&
		( fn->fkt_HCDGeneration == in->HCDNode->hn_Generation );

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	return ( present );
}

// --

static S32
ChildIdle( struct USBBase *usbbase, const struct RealFunctionNode *fn )
{
	const struct RealRequest *io;
	struct USB2_Node *node;

	S32 idle;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	idle = ! fn->fkt_ActiveIOReq;

	for ( node = usbbase->usb_IORequests.uh_Head; ( idle ) && ( node ); node = Node_Next( node ) )
	{
		io = node->un_Data;
		idle = ( io->req_Function != fn ) || ( io->req_PublicStat == IORS_User );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	return ( idle );
}

// --

static S32
PortReadyForDetach( struct USBBase *usbbase, struct intern *in, U32 port, struct USB2_PortStatus *status )
{
	S32 error;

	error = HUB__Port_Status_Get( usbbase, in, port, status );

	return ( ( ! error ) && ( status->wPortStatus & PORTSTATF_Connection ) &&
		( status->wPortStatus & PORTSTATF_Enable ) &&
		( ! ( status->wPortStatus & ( PORTSTATF_Reset | PORTSTATF_Suspend ) ) ) &&
		( ! ( status->wPortChange & PORTCHGF_Connection ) ) && ( ! HUB_Port_Is_Super( in, status ) ) );
}

// --

static S32
SendDetach( struct USBBase *usbbase, struct intern *in, struct USB2_DFUDetachRequest *request )
{
	struct RealRequest *io;
	struct USB2_SetupData setup;

	S32 error;

	io = IOREQUEST_ALLOCTAGS( USB2Tag_IOReq_EndPoint, request->Function->fkt_ControlEndPoint, TAG_END );

	if ( ! io )
	{
		return ( FALSE );
	}

	setup.RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
	setup.RequestCode = 0; // DFU_DETACH
	setup.Value = LE_SWAP16( request->Timeout );
	setup.Index = LE_SWAP16( request->Interface );
	setup.Length = 0;
	io->req_Public.io_Command = CMD_WRITE;
	io->req_Public.io_SetupData = &setup;
	io->req_Public.io_SetupLength = sizeof( setup );

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	request->Transfer = io;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	// Start conservatively before the device can receive DFU_DETACH.
	in->DFUResetDeadline = HUB_Uptime( usbbase ) + (U32) request->Timeout * 1000;
	in->ControlDeadline = in->DFUResetDeadline;
	io->req_Deadline = in->DFUResetDeadline;

	error = HUB_Control_IO( usbbase, in, &io->req_Public );

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	request->Transfer = NULL;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	IOREQUEST_FREE( io );

	return ( ! error );
}

// --

static S32
RetireChild( struct USBBase *usbbase, struct intern *in, struct RealFunctionNode *fn )
{
	S32 ready;

	while ( ( HUB_Uptime( usbbase ) < in->ControlDeadline ) && ( HUB_Can_Enumerate( usbbase, in ) ) )
	{
		SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

		ready = fn->fkt_PortRecovery == PORT_RECOVERY_READY;

		SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

		if ( ready )
		{
			return ( TRUE );
		}

		HUB_DELAY_MS( 1 );
	}

	return ( FALSE );
}

// --

static void
ContainPort( struct USBBase *usbbase, struct intern *in, U32 port, U32 address, S32 zero_held, U64 retry_after )
{
	struct USB2_PortStatus status;
	struct HUB_PortWork *work;

	S32 connected;
	S32 changed;
	S32 error;

	in->ControlDeadline = HUB_Uptime( usbbase ) + 500000;

	if ( ! HUB_Can_Enumerate( usbbase, in ) )
	{
		return;
	}

	error = HUB__Port_Status_Get( usbbase, in, port, &status );

	if ( ! error )
	{
		connected = ( status.wPortStatus & PORTSTATF_Connection ) != 0;
		changed = ( status.wPortChange & PORTCHGF_Connection ) != 0;

		if ( ! connected )
		{
			return;
		}

		// After a reset attempt a connected replacement may also be at address zero.
		if ( ( ( ! zero_held ) && ( changed ) ) || ( HUB__Port_Isolate( usbbase, in, port ) ) )
		{
			HUB_Queue_Port( usbbase, in, port, TRUE );

			work = &in->PortWork[port];

			if ( ( ! changed ) && ( work->Due < retry_after ) )
			{
				work->Due = retry_after;
				work->DebounceUntil = retry_after + 500000;
			}

			return;
		}
	}

	if ( zero_held )
	{
		HUB__Port_Hold( usbbase, in, port, 0 );
	}

	if ( address )
	{
		HUB__Port_Hold( usbbase, in, port, address );
	}

	HUB_Queue_Port( usbbase, in, port, TRUE );

	work = &in->PortWork[port];

	if ( work->Due < retry_after )
	{
		work->Due = retry_after;
		work->DebounceUntil = retry_after + 500000;
	}
}

// --

SEC_CODE void
HUB_DFUDetach( struct USBBase *usbbase, struct intern *in, struct USB2_DFUDetachRequest *request )
{
	struct USB2_HCDNode *hn;
	struct RealFunctionNode *old;
	struct RealFunctionNode *child;
	struct USB2_PortStatus status;

	U64 idle_deadline;
	U64 reset_deadline;
	U32 port;
	U32 speed;
	U32 address;
	S32 zero_held;
	S32 error;

	hn = in->HCDNode;
	old = request->Function;
	child = NULL;
	port = request->Port;
	address = 0;
	zero_held = FALSE;

	if ( ( ! port ) || ( port > in->Ports ) || ( ! in->PortWork ) ||
		( ( ! in->Function->fkt_Tier ) && ( ! hn->HCD_Functions.Port_Set_Reset ) ) || ( ! ChildPresent( usbbase, in, request ) ) ||
		( ! HUB_Can_Enumerate( usbbase, in ) ) )
	{
		return;
	}

	request->Result = USB2_DFU_DETACH_BUSY;

	// Drain I/O already submitted before the fence, before starting the DFU timer.
	idle_deadline = HUB_Uptime( usbbase ) + 250000;

	while ( ! ChildIdle( usbbase, old ) )
	{
		if ( ( HUB_Uptime( usbbase ) >= idle_deadline ) || ( ! HUB_Can_Enumerate( usbbase, in ) ) )
		{
			return;
		}

		HUB_DELAY_MS( 1 );
	}

	if ( ! SEMAPHORE_ATTEMPT( &hn->hn_AddressZero ) )
	{
		return;
	}

	zero_held = TRUE;

	SEMAPHORE_OBTAIN( &usbbase->usb_Addr_Semaphore );

	error = hn->hn_AddressHold[0].Hub[0] != 0;

	SEMAPHORE_RELEASE( &usbbase->usb_Addr_Semaphore );

	if ( error )
	{
		goto done;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	in->EnumEpoch = hn->hn_IOEpoch;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	in->ControlDeadline = HUB_Uptime( usbbase ) + 500000;
	request->Result = USB2_DFU_DETACH_GONE;

	if ( ( ! ChildPresent( usbbase, in, request ) ) || ( ! PortReadyForDetach( usbbase, in, port, &status ) ) )
	{
		goto done;
	}

	if ( ( status.wPortChange & PORTCHGF_Reset ) &&
		( HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_RESET ) ) )
	{
		goto done;
	}

	request->Result = USB2_DFU_DETACH_REQUEST_FAILED;

	if ( ! SendDetach( usbbase, in, request ) )
	{
		goto done;
	}

	request->Result = USB2_DFU_DETACH_DEADLINE;

	if ( HUB_Uptime( usbbase ) >= in->DFUResetDeadline )
	{
		goto done;
	}

	if ( ! ChildPresent( usbbase, in, request ) )
	{
		request->Result = USB2_DFU_DETACH_GONE;
		goto done;
	}

	if ( ! PortReadyForDetach( usbbase, in, port, &status ) )
	{
		if ( HUB_Uptime( usbbase ) < in->DFUResetDeadline )
		{
			request->Result = USB2_DFU_DETACH_GONE;
		}

		goto done;
	}

	if ( HUB_Uptime( usbbase ) >= in->DFUResetDeadline )
	{
		goto done;
	}

	reset_deadline = in->DFUResetDeadline;
	in->DFUResetStarted = FALSE;

	error = HUB__Port_Feature_Set( usbbase, in, port, PORT_RESET );

	// An external hub accepts reset over USB. A root hub starts it in the HCD.
	if ( ( ! error ) && ( in->Function->fkt_Tier ) && ( HUB_Uptime( usbbase ) >= reset_deadline ) )
	{
		error = USB2Err_Host_Timeout;
	}

	in->DFUResetDeadline = 0;
	in->ControlDeadline = HUB_Uptime( usbbase ) + 500000;

	if ( ! in->DFUResetStarted )
	{
		if ( error == USB2Err_Device_Detached )
		{
			request->Result = USB2_DFU_DETACH_GONE;
		}
		else if ( error != USB2Err_Host_Timeout )
		{
			request->Result = USB2_DFU_DETACH_RESET_FAILED;
		}

		goto done;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	old->fkt_PortRecovery = PORT_RECOVERY_DRAINING;
	old->fkt_PortRecoveryAfter = reset_deadline;
	hn->hn_PortRecoveryPending = TRUE;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	FUNCTION_MARKDETACH( old );

	if ( ! error )
	{
		error = HUB__Port_Reset_Finish( usbbase, in, port, &status );
	}

	if ( ! RetireChild( usbbase, in, old ) )
	{
		request->Result = USB2_DFU_DETACH_RESET_FAILED;

		ContainPort( usbbase, in, port, old->fkt_Address, TRUE, reset_deadline );
		goto done;
	}

	if ( error )
	{
		request->Result = error == USB2Err_Host_Timeout ? USB2_DFU_DETACH_DEADLINE : USB2_DFU_DETACH_RESET_FAILED;

		HUB__Port_Function_Rem( usbbase, in, port );

		ContainPort( usbbase, in, port, old->fkt_Address, TRUE, reset_deadline );
		goto done;
	}

	HUB__Port_Function_Rem( usbbase, in, port );

	request->Result = USB2_DFU_DETACH_ENUM_FAILED;

	if ( ! PortReadyForDetach( usbbase, in, port, &status ) )
	{
		request->Result = USB2_DFU_DETACH_GONE;

		ContainPort( usbbase, in, port, 0, TRUE, reset_deadline );
		goto done;
	}

	speed = USBSPEED_Full;

	if ( status.wPortStatus & PORTSTATF_Low_Speed )
	{
		speed = USBSPEED_Low;
	}
	else if ( status.wPortStatus & PORTSTATF_High_Speed )
	{
		speed = USBSPEED_High;
	}

	// Address the already-reset device. A second reset can exit DFU mode.
	child = HUB__Port_Function_Address( usbbase, in, MIN( speed, in->Function->fkt_Speed ), port, &address );

	in->ControlDeadline = HUB_Uptime( usbbase ) + 1000000;

	if ( ( ! child ) || ( ! address ) || ( ! HUB__Port_Function_SetAddr( usbbase, in, child ) ) )
	{
		ContainPort( usbbase, in, port, address, TRUE, reset_deadline );
		goto done;
	}

	SEMAPHORE_RELEASE( &hn->hn_AddressZero );

	zero_held = FALSE;

	if ( HUB__Port_Function_Configure( usbbase, in, child, port, &status ) )
	{
		request->FunctionID = child->fkt_NotifyID;
		request->Result = USB2_DFU_DETACH_OK;
		child = NULL;
	}
	else
	{
		ContainPort( usbbase, in, port, address, FALSE, reset_deadline );
	}

done:
	in->DFUResetDeadline = 0;
	in->ControlDeadline = 0;

	if ( zero_held )
	{
		SEMAPHORE_RELEASE( &hn->hn_AddressZero );
	}

	if ( child )
	{
		HUB__Port_Function_Discard( usbbase, in, child );
	}
}

// --
