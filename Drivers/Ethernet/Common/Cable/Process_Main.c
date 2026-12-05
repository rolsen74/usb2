
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static void
ServiceLink( struct devUnit *unit )
{
	if ( ( unit->unit_Configured )
#ifdef WIRED_LINK_UNCONFIGURED
		|| WIRED_LINK_UNCONFIGURED( unit )
#endif
	)
	{
		Wired_UpdateLink( unit );
	}
#ifdef WIRED_CONTROL_UNCONFIGURED
	else if ( ( ! unit->unit_ControlNeedsSetup ) && ( WIRED_CONTROL_UNCONFIGURED( unit ) ) )
	{
		Wired_PHYLink( unit );
	}
#endif
}

// --

void
unit_Process_MainLoop( struct devUnit *unit )
{
U32 mask;
U32 link_signal;
#ifdef WIRED_LINK_NOTIFY_SIGNAL
U32 notify_signal;
#endif

	link_signal = 1UL << unit->unit_LinkPort->mp_SigBit;

	Wired_ArmLinkTimer( unit );

	while( unit->unit_Running == TRUE )
	{
#ifdef WIRED_LINK_NOTIFY_SIGNAL
		notify_signal = WIRED_LINK_NOTIFY_SIGNAL( unit );
#endif
		mask = IExec->Wait( 0
			| SIGBREAKF_CTRL_C
			| link_signal
			| unit->unit_USBRegister->Stack_MsgPortBit
			| unit->unit_BeginIOMsgPortBit
			| unit->unit_USBBulkIn->MsgPortBit
			| unit->unit_USBBulkOut->MsgPortBit
#ifdef WIRED_LINK_NOTIFY_SIGNAL
			| notify_signal
#endif

		);

		/* Handle Messages from USB Stack */
		if ( mask & unit->unit_USBRegister->Stack_MsgPortBit )
		{
			Handle_USBFunction( unit );
		}

		if ( ( ! unit->unit_Running ) || ( mask & SIGBREAKF_CTRL_C ) )
		{
#ifdef WIRED_SHUTDOWN_FILTER
			if ( unit->unit_Running )
			{
				WIRED_SHUTDOWN_FILTER( unit );
			}
#endif

#ifdef WIRED_STOP_TRAFFIC
			if ( ( unit->unit_Running ) && ( ! WIRED_STOP_TRAFFIC( unit ) ) )
			{
				WIRED_STOP_TRAFFIC( unit );
			}
#endif

			unit->unit_Running = FALSE;

			break;
		}

		if ( ( mask & link_signal ) && ( IExec->CheckIO( & unit->unit_LinkTimer->Request ) ) )
		{
			IExec->WaitIO( & unit->unit_LinkTimer->Request );

			unit->unit_LinkTimerPending = FALSE;

#ifdef WIRED_SERVICE_RX_OWNER
			WIRED_SERVICE_RX_OWNER( unit );
#endif

#ifdef WIRED_POWER_PAUSED
			if ( ! WIRED_POWER_PAUSED( unit ) )
#endif
			{
#ifdef WIRED_REFRESH_FILTER
				WIRED_REFRESH_FILTER( unit );
#endif

				ServiceLink( unit );
			}

			Wired_ArmLinkTimer( unit );
		}
#ifdef WIRED_LINK_NOTIFY_SIGNAL
		else if ( mask & notify_signal )
		{
			ServiceLink( unit );
		}
#endif

		/* Handle Messages from Network Stack */
		if ( mask & unit->unit_BeginIOMsgPortBit )
		{
#ifdef WIRED_SERVICE_RX_OWNER
			WIRED_SERVICE_RX_OWNER( unit );
#endif

			Handle_BeginIOMessages( unit );
			Handle_AbortIOMessages( unit );

#ifdef WIRED_TX_BATCH
			if ( WIRED_TX_BATCH_ENABLED( unit ) )
			{
				Schedule_TxIOReq( unit );
			}
#endif
		}

		/* Handle Incomming BulkIn Packets */
		if ( mask & unit->unit_USBBulkIn->MsgPortBit )
		{
			Handle_BulkInMessages( unit );
		}

		/* Handle Outgoing BulkOut Packets */
		if ( mask & unit->unit_USBBulkOut->MsgPortBit )
		{
			Handle_BulkOutMessages( unit );
		}

	}

	if ( unit->unit_Online )
	{
		unit->unit_Online = FALSE;

		SignalSanaEvent( unit, S2EVENT_OFFLINE );
	}
}

// --
