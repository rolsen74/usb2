
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/Wacom.h"
#include <dos/dos.h>

// --

static S32
Detached( struct WacomTablet *tablet, U32 signals )
{
	struct USB2_NotifyMessage *msg;

	S32 detached;

	detached = ( signals & SIGBREAKF_CTRL_C ) != 0;

	while( ( msg = (PTR) IExec->GetMsg( tablet->Registration->Stack_MsgPort ) ) )
	{
		if ( msg->nm_Command == USBNC_Detached )
		{
			detached = TRUE;
		}

		IExec->ReplyMsg( (PTR) msg );
	}

	return ( detached );
}

// --

void
Wacom_Run( struct WacomTablet *tablet )
{
	struct USB2_IORequest *ioreq;
	struct WacomSample sample;

	U32 wait;
	U32 signals;
	U32 size;
	S32 stopped;
	S32 recovered;

	ioreq = tablet->Interrupt->IORequests[0];
	ioreq->io_Command = CMD_READ;
	ioreq->io_Data = tablet->Interrupt->Buffers[0];
	ioreq->io_Length = tablet->Interrupt->BufferSize;
	wait = tablet->Interrupt->MsgPortBit | tablet->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;
	recovered = FALSE;

	signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );

	while( ! Detached( tablet, signals ) )
	{
		IExec->SendIO( (PTR) ioreq );

		stopped = FALSE;

		while( ! IExec->CheckIO( (PTR) ioreq ) )
		{
			signals = IExec->Wait( wait );

			if ( Detached( tablet, signals ) )
			{
				stopped = TRUE;

				if ( ! IExec->CheckIO( (PTR) ioreq ) )
				{
					IExec->AbortIO( (PTR) ioreq );
				}

				break;
			}
		}

		IExec->WaitIO( (PTR) ioreq );

		if ( stopped )
		{
			break;
		}

		if ( ioreq->io_Error )
		{
			if ( ( ioreq->io_Error != USB2Err_Host_Stall ) || ( recovered ) ||
				( ! tablet->USB->USB2_EPRes_Destall( tablet->Interrupt ) ) )
			{
				break;
			}

			recovered = TRUE;
		}
		else
		{
			recovered = FALSE;
			size = ( ioreq->io_Actual < ioreq->io_Length ) ? ioreq->io_Actual : ioreq->io_Length;

			if ( Wacom_Data( ioreq->io_Data, size, &sample ) )
			{
				Wacom_Position( tablet, &sample );

				Wacom_Buttons( tablet, sample.Buttons );
			}
		}

		signals = IExec->SetSignal( 0, SIGBREAKF_CTRL_C );
	}
}

// --
