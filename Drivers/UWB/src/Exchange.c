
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

static S32
Wait_Transfer( struct UWBController *controller, struct USB2_EPResource *endpoint )
{
	struct USB2_IORequest *request;

	U32 signals;
	U32 mask;

	request = endpoint->IORequests[0];
	mask = endpoint->MsgPortBit | controller->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	while ( ! IExec->CheckIO( (PTR) request ) )
	{
		signals = IExec->Wait( mask );

		if ( UWB_Check_Stop( controller, signals ) )
		{
			if ( ! IExec->CheckIO( (PTR) request ) )
			{
				IExec->AbortIO( (PTR) request );
			}

			break;
		}
	}

	IExec->WaitIO( (PTR) request );

	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	return ( ( ! UWB_Check_Stop( controller, signals ) ) && ( ! request->io_Error ) );
}

// --

S32
UWB_Exchange( struct UWBController *controller, U8 *command, U16 length )
{
	struct USB2_EPResource *control;
	struct USB2_IORequest *out;
	struct USB2_IORequest *in;
	struct USB2_SetupData *setup;

	const U8 *reply;
	U32 tries;
	U32 signals;
	S32 sent;

	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	if ( UWB_Check_Stop( controller, signals ) )
	{
		return ( -1 );
	}

	control = controller->Registration->Res_Control;
	out = control->IORequests[0];
	in = controller->Events->IORequests[0];
	setup = control->SetupData;
	reply = controller->Events->Buffers[0];

	setup->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = UWB_EXEC_RC_CMD;
	setup->Value = 0;
	setup->Index = LE_SWAP16( controller->Info.InterfaceNumber );
	setup->Length = LE_SWAP16( length );
	out->io_Command = CMD_WRITE;
	out->io_SetupData = setup;
	out->io_SetupLength = sizeof( *setup );
	out->io_Data = command;
	out->io_Length = length;
	out->io_TimeOut = UWB_TRANSFER_TIMEOUT;
	in->io_Command = CMD_READ;
	in->io_Data = (PTR) reply;
	in->io_Length = controller->Events->BufferSize;
	in->io_TimeOut = UWB_TRANSFER_TIMEOUT;

	// Post the notification read before issuing EXEC_RC_CMD on endpoint zero.
	IExec->SendIO( (PTR) in );

	IExec->SendIO( (PTR) out );

	sent = Wait_Transfer( controller, control );

	out->io_Data = NULL;

	if ( ( ! sent ) || ( out->io_Actual != length ) )
	{
		if ( ! IExec->CheckIO( (PTR) in ) )
		{
			IExec->AbortIO( (PTR) in );
		}

		IExec->WaitIO( (PTR) in );

		return ( -1 );
	}

	// Ignore indications and stale replies without allowing an unbounded probe.
	for ( tries = 0; ; tries++ )
	{
		if ( ! Wait_Transfer( controller, controller->Events ) )
		{
			return ( -1 );
		}

		if ( ( in->io_Actual >= 4 ) && ( in->io_Actual <= in->io_Length ) &&
			( reply[0] == command[0] ) && ( reply[1] == command[1] ) &&
			( reply[2] == command[2] ) && ( reply[3] == command[3] ) )
		{
			return ( in->io_Actual );
		}

		if ( tries == 3 )
		{
			return ( -1 );
		}

		IExec->SendIO( (PTR) in );
	}
}

// --
