
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "Commands.h"

// --

void
s2_ConfigInterface( struct devUnit *unit, struct IOSana2Req *ioreq )
{
	static const U8 zero[6] = { 0 };

	if ( ( IS_MULTICAST( ioreq->ios2_SrcAddr ) ) ||
		( memcmp( ioreq->ios2_SrcAddr, zero, sizeof( zero ) ) == 0 ) )
    {
	    ioreq->ios2_Req.io_Error= S2ERR_BAD_ADDRESS;
	    ioreq->ios2_WireError   = 0;
	    goto bailout;
    }

	if ( ( unit->unit_Configured ) && ( unit->unit_Online ) )
    {
	    ioreq->ios2_Req.io_Error= IOERR_SELFTEST;
	    ioreq->ios2_WireError   = 0;
	    goto bailout;
    }

#ifdef WIRED_PREPARE_RECONFIGURE
	if ( ! WIRED_PREPARE_RECONFIGURE( unit ) )
	{
		ioreq->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
		ioreq->ios2_WireError = S2WERR_GENERIC_ERROR;

		goto bailout;
	}
#endif

	if ( ( ( unit->unit_ControlNeedsSetup ) && ( ! Driver_Setup( unit ) ) ) ||
		( ! Wired_SetMacAddress( unit, ioreq->ios2_SrcAddr ) ) )
	{
		ioreq->ios2_Req.io_Error = S2ERR_BAD_STATE;
		ioreq->ios2_WireError = S2WERR_GENERIC_ERROR;

		goto bailout;
	}

#ifdef WIRED_FIXED_ADDRESS
	if ( WIRED_FIXED_ADDRESS( unit ) )
	{
		memcpy( ioreq->ios2_SrcAddr, unit->unit_CurrentAddress, 6 );
	}
	else
#endif
	{
		memcpy( unit->unit_CurrentAddress, ioreq->ios2_SrcAddr, 6 );
	}

	ITimer->GetSysTime( & unit->unit_LastStart );

#ifdef WIRED_START_STATS
	WIRED_START_STATS( unit, FALSE );
#endif

	ioreq->ios2_WireError = 0;
	unit->unit_Configured = TRUE;
	unit->unit_Online = TRUE;

	Wired_UpdateLink( unit );

	Schedule_RxIOReq( unit );

	SignalSanaEvent( unit, S2EVENT_ONLINE | S2EVENT_CONFIGCHANGED );

bailout:

	ReplySanaRequest( unit, (PTR) ioreq );

}

// --
