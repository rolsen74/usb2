/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void Audio_Free( struct AudioUnit *unit )
{
struct IOStdReq *ioreq;
struct AudioBase *base;

S32 error;

	if ( ! unit )
	{
		return;
	}

	base = unit->Base;

	if ( unit->ClockGate )
	{
		ObtainSemaphore( &unit->ClockGate->Lock );
	}

	Audio_ClockMonitorFree( unit );

	ObtainSemaphore( & base->Semaphore );
	error = unit->Detached ? USB2Err_Device_Detached : IOERR_ABORTED;
	unit->Detached = TRUE;
	ReleaseSemaphore( & base->Semaphore );

	Audio_ImplicitDisconnect( unit );

	Audio_Read_Stop( unit );

	Audio_Write_Stop( unit, error );

	Audio_Read_Reply( unit, error );

	Audio_RawStop( unit, error );

	Audio_ClockWatchStop( unit, error );

	Audio_IdleAlternate( unit );

	if ( unit->BeginPort )
	{
		while(( ioreq = (PTR) GetMsg( unit->BeginPort ) ))
		{
			ioreq->io_Error = error;
			ReplyMsg( (PTR) ioreq );
		}
	}

	if ( unit->Register )
	{
		USB2_Reg_Unregister( unit->Register );
		unit->Register = NULL;
	}

	if ( unit->BeginPort )
	{
		FreeSysObject( ASOT_PORT, unit->BeginPort );
	}

	ObtainSemaphore( & base->Semaphore );
	if ( ( unit->UnitNr < AUDIO_NATIVE_MAX_UNITS ) && ( base->Slots[unit->UnitNr].Unit == unit ) )
	{
		struct AudioSlot *slot;

		slot = & base->Slots[unit->UnitNr];

		if ( ( slot->Open ) && ( slot->NoReconnect ) )
		{
			// The endpoint can return to this slot while the old handle stays detached.
			slot->OpenDetached = TRUE;
		}
		else if ( ( slot->Open ) && ( ! unit->ReconnectRate ) )
		{
			slot->Rate = unit->Format.SampleRate;
		}

		slot->Unit = NULL;
	}

	ReleaseSemaphore( & base->Semaphore );

	FreeVec( unit->ImplicitSources );

	if ( unit->ClockGate )
	{
		ReleaseSemaphore( &unit->ClockGate->Lock );

		Audio_ClockGateRelease( unit );
	}

	FreeVec( unit );
}

// --
