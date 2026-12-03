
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

#define DEVICE_REMOTE_WAKEUP 1U
#define PORT_POWER_TIMEOUT 500000U

// --

static SEC_CODE U32
PowerState( struct USBBase *usbbase, struct RealFunctionNode *fn, U32 clear, U32 set )
{
	U32 state;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	state = ( fn->fkt_PowerState & ~clear ) | set;
	fn->fkt_PowerState = state;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	return ( state );
}

// --

static SEC_CODE S32
Status( struct USBBase *usbbase, struct intern *in, U32 port, struct USB2_PortStatus *status )
{
	S32 error;

	error = HUB__Port_Status_Get( usbbase, in, port, status );

	if ( error )
	{
		return ( error );
	}

	if ( ( status->wPortChange & PORTCHGF_Connection ) ||
		( ( status->wPortStatus & ( PORTSTATF_Connection | PORTSTATF_Enable ) ) !=
			( PORTSTATF_Connection | PORTSTATF_Enable ) ) ||
		( status->wPortStatus & PORTSTATF_Reset ) )
	{
		return ( USB2Err_Device_Detached );
	}

	return ( USB2Err_NoError );
}

// --

static SEC_CODE S32
PortSuspended( struct intern *in, const struct USB2_PortStatus *status )
{
	if ( HUB_Port_Is_Super( in, status ) )
	{
		return ( HUB_PORT_LINK_STATE( status->wPortStatus ) == 3 );
	}

	return ( ( status->wPortStatus & PORTSTATF_Suspend ) != 0 );
}

// --

static SEC_CODE S32
SetPortSuspend( struct USBBase *usbbase, struct intern *in, struct USB2_PortPowerRequest *request, S32 suspend )
{
	if ( request->Function->fkt_Speed >= USBSPEED_Super )
	{
		return ( HUB__Port_Feature_SetParam( usbbase, in, request->Port, PORT_LINK_STATE, suspend ? 3 : 0 ) );
	}

	if ( suspend )
	{
		return ( HUB__Port_Feature_Set( usbbase, in, request->Port, PORT_SUSPEND ) );
	}

	return ( HUB__Port_Feature_Clr( usbbase, in, request->Port, PORT_SUSPEND ) );
}

// --

static SEC_CODE S32
WaitState( struct USBBase *usbbase, struct intern *in, U32 port, S32 suspended )
{
	struct USB2_PortStatus status;

	S32 error;

	do
	{
		error = Status( usbbase, in, port, &status );

		if ( error )
		{
			return ( error );
		}

		if ( ( PortSuspended( in, &status ) == suspended ) &&
			( ( suspended ) || ( ! HUB_Port_Is_Super( in, &status ) ) || ( HUB_PORT_LINK_STATE( status.wPortStatus ) == 0 ) ) )
		{
			return ( USB2Err_NoError );
		}

		HUB_DELAY_MS( 1 );
	}
	while( HUB_Uptime( usbbase ) < in->ControlDeadline );

	return ( USB2Err_Host_Timeout );
}

// --

static SEC_CODE S32
WakeFeature( struct USBBase *usbbase, struct intern *in, struct USB2_PortPowerRequest *request, S32 enable )
{
	struct RealRequest *io;
	struct USB2_SetupData setup;

	S32 error;

	io = IOREQUEST_ALLOCTAGS( USB2Tag_IOReq_EndPoint, request->Function->fkt_ControlEndPoint, TAG_END );

	if ( ! io )
	{
		return ( USB2Err_Stack_NoMemory );
	}

	setup.RequestType = REQTYPE_Write | REQTYPE_Standard | REQTYPE_Device;
	setup.RequestCode = enable ? REQCODE_Set_Feature : REQCODE_Clear_Feature;
	setup.Value = LE_SWAP16( DEVICE_REMOTE_WAKEUP );
	setup.Index = 0;
	setup.Length = 0;
	io->req_Public.io_Command = CMD_WRITE;
	io->req_Public.io_SetupData = &setup;
	io->req_Public.io_SetupLength = sizeof( setup );
	io->req_Deadline = in->ControlDeadline;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	request->Transfer = io;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	error = HUB_Control_IO( usbbase, in, &io->req_Public );

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	request->Transfer = NULL;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	IOREQUEST_FREE( io );

	return ( error );
}

// --

static SEC_CODE S32
WakeResultUncertain( S32 error )
{
	return ( ( error != USB2Err_Host_Stall ) && ( error != USB2Err_Stack_NoMemory ) &&
		( error != USB2Err_Device_Detached ) );
}

// --

static SEC_CODE S32
ClearWake( struct USBBase *usbbase, struct intern *in, struct USB2_PortPowerRequest *request )
{
	S32 error;

	if ( ! ( PowerState( usbbase, request->Function, 0, 0 ) & USB2_PORT_POWER_WAKE_PENDING ) )
	{
		return ( USB2Err_NoError );
	}

	error = WakeFeature( usbbase, in, request, FALSE );

	if ( ! error )
	{
		PowerState( usbbase, request->Function, USB2_PORT_POWER_WAKE_PENDING, 0 );
	}
	else if ( WakeResultUncertain( error ) )
	{
		PowerState( usbbase, request->Function, USB2_PORT_POWER_WAKE_PENDING, USB2_PORT_POWER_WAKE_UNKNOWN );
	}

	return ( error );
}

// --

static SEC_CODE S32
Suspend( struct USBBase *usbbase, struct intern *in, struct USB2_PortPowerRequest *request )
{
	S32 error;
	S32 rollback;

	if ( request->Flags & USB2_PORT_POWER_ARM_WAKE )
	{
		error = WakeFeature( usbbase, in, request, TRUE );

		if ( ! error )
		{
			PowerState( usbbase, request->Function, USB2_PORT_POWER_WAKE_PENDING, USB2_PORT_POWER_WAKE_ARMED );
		}
		else if ( WakeResultUncertain( error ) )
		{
			PowerState( usbbase, request->Function, USB2_PORT_POWER_WAKE_PENDING, USB2_PORT_POWER_WAKE_UNKNOWN );
		}
	}
	else
	{
		error = ClearWake( usbbase, in, request );
	}

	if ( error )
	{
		in->ControlDeadline = HUB_Uptime( usbbase ) + PORT_POWER_TIMEOUT;

		ClearWake( usbbase, in, request );

		return ( error );
	}

	error = SetPortSuspend( usbbase, in, request, TRUE );

	if ( ! error )
	{
		error = WaitState( usbbase, in, request->Port, TRUE );
	}

	if ( ! error )
	{
		PowerState( usbbase, request->Function, USB2_PORT_POWER_REMOTE_RESUME | USB2_PORT_POWER_BLOCKED,
			USB2_PORT_POWER_SUSPENDED );
	}
	else
	{
		// A timed-out port write might have reached the hub.
		PowerState( usbbase, request->Function, USB2_PORT_POWER_REMOTE_RESUME | USB2_PORT_POWER_BLOCKED,
			USB2_PORT_POWER_UNKNOWN );

		in->ControlDeadline = HUB_Uptime( usbbase ) + PORT_POWER_TIMEOUT;

		rollback = SetPortSuspend( usbbase, in, request, FALSE );

		if ( ( ! rollback ) && ( ! WaitState( usbbase, in, request->Port, FALSE ) ) )
		{
			HUB_DELAY_MS( 10 );

			if ( ! WaitState( usbbase, in, request->Port, FALSE ) )
			{
				PowerState( usbbase, request->Function, USB2_PORT_POWER_BLOCKED, 0 );

				ClearWake( usbbase, in, request );
			}
		}
	}

	return ( error );
}

// --

static SEC_CODE S32
Resume( struct USBBase *usbbase, struct intern *in, struct USB2_PortPowerRequest *request, S32 physical_suspend )
{
	S32 error;

	if ( physical_suspend )
	{
		error = SetPortSuspend( usbbase, in, request, FALSE );

		if ( error )
		{
			if ( WakeResultUncertain( error ) )
			{
				PowerState( usbbase, request->Function, USB2_PORT_POWER_BLOCKED, USB2_PORT_POWER_UNKNOWN );
			}

			return ( error );
		}
	}

	error = WaitState( usbbase, in, request->Port, FALSE );

	if ( ! error )
	{
		HUB_DELAY_MS( 10 );

		error = WaitState( usbbase, in, request->Port, FALSE );
	}

	if ( error )
	{
		PowerState( usbbase, request->Function, USB2_PORT_POWER_BLOCKED, USB2_PORT_POWER_UNKNOWN );

		return ( error );
	}

	error = ClearWake( usbbase, in, request );

	PowerState( usbbase, request->Function, USB2_PORT_POWER_BLOCKED,
		( ( ! physical_suspend ) && ( request->State & USB2_PORT_POWER_SUSPENDED ) ) ? USB2_PORT_POWER_REMOTE_RESUME : 0 );

	return ( error );
}

// --

SEC_CODE void
HUB_PortPower( struct USBBase *usbbase, struct intern *in, struct USB2_PortPowerRequest *request )
{
	struct USB2_PortStatus status;
	struct RealFunctionNode *fn;

	U64 deadline;
	U32 epoch;
	S32 error;

	fn = request->Function;

	if ( ( ! request->Port ) || ( request->Port > in->Ports ) ||
		( in->PortFunctions[request->Port] != fn ) ||
		( fn->fkt_HCDGeneration != in->HCDNode->hn_Generation ) ||
		( fn->fkt_Detach ) || ( fn->fkt_FreeMe ) )
	{
		return;
	}

	deadline = in->ControlDeadline;
	epoch = in->EnumEpoch;
	in->EnumEpoch = in->HCDNode->hn_IOEpoch;
	in->ControlDeadline = HUB_Uptime( usbbase ) + PORT_POWER_TIMEOUT;

	error = Status( usbbase, in, request->Port, &status );

	if ( ! error )
	{
		if ( PortSuspended( in, &status ) )
		{
			PowerState( usbbase, fn, USB2_PORT_POWER_BLOCKED, USB2_PORT_POWER_SUSPENDED );
		}

		if ( request->Operation == USB2_PORT_POWER_SUSPEND )
		{
			if ( PortSuspended( in, &status ) )
			{
				error = USB2Err_Device_Nak;
			}
			else
			{
				error = Suspend( usbbase, in, request );
			}
		}
		else if ( request->Operation == USB2_PORT_POWER_RESUME )
		{
			error = Resume( usbbase, in, request, PortSuspended( in, &status ) );
		}
		else if ( ( ! PortSuspended( in, &status ) ) &&
			( request->State & ( USB2_PORT_POWER_BLOCKED | USB2_PORT_POWER_WAKE_PENDING ) ) )
		{
			error = Resume( usbbase, in, request, FALSE );
		}
	}

	request->Result = error;
	in->ControlDeadline = deadline;
	in->EnumEpoch = epoch;
}

// --

SEC_CODE void
HUB_ObservePortResume( struct USBBase *usbbase, struct intern *in, U32 port )
{
	struct USB2_PortPowerRequest request;
	struct USB2_PortStatus status;
	struct RealFunctionNode *fn;

	U64 deadline;
	U32 epoch;
	S32 error;

	fn = in->PortFunctions[port];

	if ( ! fn )
	{
		return;
	}

	MEM_SET( &request, 0, sizeof( request ) );

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	request.State = fn->fkt_PowerState;

	if ( ( fn->fkt_Detach ) || ( fn->fkt_FreeMe ) ||
		( fn->fkt_HCDGeneration != in->HCDNode->hn_Generation ) ||
		( ! ( request.State & USB2_PORT_POWER_BLOCKED ) ) )
	{
		fn->fkt_ObserveResume = FALSE;

		SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

		return;
	}

	// The port change has already been acknowledged. Keep a retry if needed.
	fn->fkt_ObserveResume = TRUE;

	if ( fn->fkt_PowerRequest )
	{
		SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

		return;
	}

	request.Function = fn;
	request.Port = port;
	fn->fkt_PowerRequest = &request;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	deadline = in->ControlDeadline;
	epoch = in->EnumEpoch;
	in->EnumEpoch = in->HCDNode->hn_IOEpoch;
	in->ControlDeadline = HUB_Uptime( usbbase ) + PORT_POWER_TIMEOUT;

	error = Status( usbbase, in, port, &status );

	if ( ( ! error ) && ( ! PortSuspended( in, &status ) ) )
	{
		error = Resume( usbbase, in, &request, FALSE );
	}

	in->ControlDeadline = deadline;
	in->EnumEpoch = epoch;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	fn->fkt_PowerRequest = NULL;
	fn->fkt_ObserveResume = ( error ) && ( error != USB2Err_Device_Detached ) &&
		( fn->fkt_PowerState & USB2_PORT_POWER_BLOCKED );

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );
}

// --
