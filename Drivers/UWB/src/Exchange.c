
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

static void
WaitControl( struct UWBController *controller, struct USB2_EPResource *endpoint, U32 mask )
{
	struct USB2_IORequest *request;
	struct IORequest *clock;

	U32 signals;

	request = endpoint->IORequests[0];
	clock = &controller->ClockRequest->Request;
	mask |= endpoint->MsgPortBit;

	while ( ( ! IExec->CheckIO( (PTR) request ) ) && ( ! IExec->CheckIO( clock ) ) )
	{
		signals = IExec->Wait( mask );

		if ( UWB_Check_Stop( controller, signals ) )
		{
			break;
		}
	}

	if ( ! IExec->CheckIO( (PTR) request ) )
	{
		IExec->AbortIO( (PTR) request );
	}

	IExec->WaitIO( (PTR) request );

	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	UWB_Check_Stop( controller, signals );
}

// --

void
UWB_Exchange( struct UWBController *controller, struct UWBRequest *command )
{
	struct USB2_EPResource *control;
	struct USB2_IORequest *out;
	struct USB2_SetupData *setup;
	struct TimeRequest *clock;

	U8 *input;
	U32 signals;
	U32 mask;
	U32 contexts;
	U32 attempts;
	S32 expired;
	S32 notificationResponse;

	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	if ( UWB_Check_Stop( controller, signals ) )
	{
		command->Result = USB2_UWB_DETACHED;

		return;
	}

	UWB_PollEvents( controller, NULL, NULL );

	if ( controller->Stopped )
	{
		command->Result = USB2_UWB_DETACHED;

		return;
	}

	notificationResponse = command->Input[3] == 0xff;

	if ( ! notificationResponse )
	{
		// Restore receive ownership before issuing a command that expects a confirmation.
		UWB_RecoverEvents( controller );

		signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

		if ( UWB_Check_Stop( controller, signals ) )
		{
			command->Result = USB2_UWB_DETACHED;

			return;
		}

		for ( attempts = 0; attempts < 4; attempts++ )
		{
			UWB_StartEvents( controller );

			if ( ( controller->EventPending ) && ( ! IExec->CheckIO( (PTR) controller->Events->IORequests[0] ) ) )
			{
				break;
			}

			UWB_PollEvents( controller, NULL, NULL );

			if ( ( controller->Stopped ) || ( controller->EventStall ) || ( controller->EventRetry ) )
			{
				break;
			}
		}

		if ( ! controller->EventPending )
		{
			command->Result = controller->Stopped ? USB2_UWB_DETACHED : USB2_UWB_IO_ERROR;

			return;
		}
	}

	input = controller->CommandData;

	IExec->CopyMem( command->Input, input, command->Length );


	if ( ! notificationResponse )
	{
		for ( contexts = 0; contexts < 254; contexts++ )
		{
			if ( ++controller->Context == 255 )
			{
				controller->Context = 1;
			}

			if ( ! controller->RetiredContext[controller->Context] )
			{
				break;
			}
		}

		if ( contexts == 254 )
		{
			command->Result = USB2_UWB_CONTEXT_EXHAUSTED;

			return;
		}

		input[3] = controller->Context;
	}

	control = controller->Registration->Res_Control;
	out = control->IORequests[0];
	setup = control->SetupData;
	setup->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = UWB_EXEC_RC_CMD;
	setup->Value = 0;
	setup->Index = LE_SWAP16( controller->Info.InterfaceNumber );
	setup->Length = LE_SWAP16( command->Length );
	out->io_Command = CMD_WRITE;
	out->io_SetupData = setup;
	out->io_SetupLength = sizeof( *setup );
	out->io_Data = input;
	out->io_Length = command->Length;
	out->io_Actual = 0;
	out->io_TimeOut = MIN( command->Timeout, UWB_TRANSFER_TIMEOUT );

	clock = controller->ClockRequest;
	clock->Request.io_Command = TR_ADDREQUEST;
	clock->Time.Seconds = command->Timeout / 1000000U;
	clock->Time.Microseconds = command->Timeout % 1000000U;
	mask = controller->Registration->Stack_MsgPortBit |
		SIGBREAKF_CTRL_C | ( 1UL << controller->ClockPort->mp_SigBit );
	command->Result = USB2_UWB_TIMEOUT;

	IExec->SendIO( &clock->Request );

	if ( IExec->CheckIO( &clock->Request ) )
	{
		out->io_Data = NULL;

		IExec->WaitIO( &clock->Request );

		return;
	}

	IExec->SendIO( (PTR) out );

	WaitControl( controller, control, mask );

	out->io_Data = NULL;

	expired = IExec->CheckIO( &clock->Request ) != NULL;

	if ( out->io_Error == USB2Err_Device_Detached )
	{
		controller->Stopped = TRUE;
	}

	if ( ( controller->Stopped ) || ( expired ) || ( out->io_Error ) || ( out->io_Actual != command->Length ) )
	{
		command->Result = ( expired || ( out->io_Error == USB2Err_Host_Timeout ) ) ?
			USB2_UWB_TIMEOUT : USB2_UWB_IO_ERROR;

		// A rejected command with no accepted bytes cannot produce a confirmation.
		if ( ( ! out->io_Actual ) && ( ( out->io_Error == USB2Err_Host_Stall ) ||
			( out->io_Error == USB2Err_Device_Nak ) ) )
		{
			goto finish;
		}

		goto retire;
	}

	if ( notificationResponse )
	{
		command->Result = USB2_UWB_OK;

		goto finish;
	}

	mask |= controller->Events->MsgPortBit;

	while ( ! IExec->CheckIO( &clock->Request ) )
	{
		UWB_PollEvents( controller, input, command );

		if ( ( command->Actual ) || ( controller->Stopped ) || ( command->Result == USB2_UWB_IO_ERROR ) )
		{
			break;
		}

		UWB_StartEvents( controller );

		if ( ( controller->EventPending ) && ( IExec->CheckIO( (PTR) controller->Events->IORequests[0] ) ) )
		{
			continue;
		}

		signals = IExec->Wait( mask );

		if ( UWB_Check_Stop( controller, signals ) )
		{
			break;
		}
	}

retire:
	if ( ( ! notificationResponse ) && ( ! command->Actual ) )
	{
		controller->RetiredContext[controller->Context] = TRUE;
	}

finish:
	if ( ! IExec->CheckIO( &clock->Request ) )
	{
		IExec->AbortIO( &clock->Request );
	}

	IExec->WaitIO( &clock->Request );

	if ( controller->Stopped )
	{
		command->Result = USB2_UWB_DETACHED;
		command->Actual = 0;
	}
}

// --
