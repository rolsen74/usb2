
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
Printer_ControlIO( struct PrinterUnit *unit, struct IORequest *request )
{
	struct USB2_Register *reg;
	struct USB2_IORequest *io;

	U32 timer_bit;
	U32 outer;
	U32 pending;
	U32 wait;
	U32 mask;
	S32 cancelled;
	S32 error;

	reg = unit->unit_USB_Register;
	io = reg->Res_Control->IORequests[0];
	timer_bit = 1UL << unit->unit_CloseTimerPort->mp_SigBit;
	outer = reg->Stack_MsgPortBit | unit->unit_PRT_Abort_MsgPortBit | timer_bit | SIGBREAKF_CTRL_C;
	wait = outer | reg->Res_Control->MsgPortBit;
	pending = 0;
	cancelled = ( request->io_Flags & IOPARF_ABORT ) ||
		( SetSignal( 0, 0 ) & ( reg->Stack_MsgPortBit | SIGBREAKF_CTRL_C ) ) ||
		( ( unit->unit_CloseTimer.Pending ) && ( CheckIO( (PTR) unit->unit_CloseTimer.Request ) ) );

	if ( cancelled )
	{
		return ( IOERR_ABORTED );
	}

	SendIO( (PTR) io );

	while ( ! CheckIO( (PTR) io ) )
	{
		mask = Wait( wait );
		pending |= mask & outer;
		cancelled = ( request->io_Flags & IOPARF_ABORT ) ||
			( mask & ( reg->Stack_MsgPortBit | SIGBREAKF_CTRL_C ) ) ||
			( ( unit->unit_CloseTimer.Pending ) && ( CheckIO( (PTR) unit->unit_CloseTimer.Request ) ) );

		if ( cancelled )
		{
			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	if ( pending )
	{
		Signal( FindTask( NULL ), pending );
	}

	return ( error );
}

// --
