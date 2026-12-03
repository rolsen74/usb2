
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define AUDIO_CLOCK_POLL_US 250000

SEC_CODE S32
Audio_ClockMonitorInit( struct AudioUnit *unit )
{
	unit->ClockPort = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! unit->ClockPort )
	{
		return ( FALSE );
	}

	unit->ClockTimer = AllocSysObjectTags( ASOT_IOREQUEST,
		ASOIOR_Size, sizeof( *unit->ClockTimer ), ASOIOR_ReplyPort, unit->ClockPort, TAG_END );

	if ( ! unit->ClockTimer )
	{
		return ( FALSE );
	}

	unit->ClockTimerOpen = OpenDevice( "timer.device", UNIT_MICROHZ, (PTR) unit->ClockTimer, 0 ) == 0;

	return ( unit->ClockTimerOpen );
}

// --

SEC_CODE void
Audio_ClockMonitorFree( struct AudioUnit *unit )
{
	if ( unit->ClockTimerPending )
	{
		if ( ! CheckIO( (PTR) unit->ClockTimer ) )
		{
			AbortIO( (PTR) unit->ClockTimer );
		}

		WaitIO( (PTR) unit->ClockTimer );

		unit->ClockTimerPending = FALSE;
	}

	if ( unit->ClockTimerOpen )
	{
		CloseDevice( (PTR) unit->ClockTimer );
	}

	if ( unit->ClockTimer )
	{
		FreeSysObject( ASOT_IOREQUEST, unit->ClockTimer );
	}

	if ( unit->ClockPort )
	{
		FreeSysObject( ASOT_PORT, unit->ClockPort );
	}
}

// --

static void
LoseClock( struct AudioUnit *unit, S32 shared )
{
	if ( ! unit->ClockDirty )
	{
		Audio_ClockInvalidatePeers( unit, shared );
	}

	unit->ClockRecoveryRate = unit->Format.SampleRate;
	unit->ClockRecoveryEncoding = unit->Format.Encoding;
	unit->ClockRecoveryChannels = unit->Format.Channels;
	unit->ClockRecoveryPositions = unit->Layout.PositionMask;
	unit->ClockRecoveryBits = unit->Format.BitsPerSample;
	unit->ClockRecoveryCluster = unit->ClusterSignature;
	unit->ClockRecoveryFormatCode = unit->StreamFormatCode;
	unit->ClockRecoveryAlt = unit->AltNr;
	unit->ClockFault = TRUE;
	unit->ClockDirty = FALSE;
	unit->ImplicitRunning = FALSE;

	Audio_ImplicitDisconnect( unit );

	Audio_Read_Stop( unit );

	Audio_Read_Reply( unit, AUDIO_ERR_CLOCK_LOST );

	Audio_Write_Stop( unit, AUDIO_ERR_CLOCK_LOST );

	Audio_RawStop( unit, AUDIO_ERR_CLOCK_LOST );

	Audio_IdleAlternate( unit );

	Audio_ClockNotify( unit, AUDIO_CLOCK_LOST, 0 );
}

// --

static void
RecoverClock( struct AudioUnit *unit )
{
	struct AudioClockPath clock;

	U32 rate;
	U32 effective;

	if ( ( unit->ReadCount ) || ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->RawActive ) || ( unit->ImplicitRunning ) )
	{
		return;
	}

	if ( ( Audio_CurrentClockPath( unit, &clock ) ) && ( Audio_ClockUsable( unit, &clock ) ) &&
		( Audio_ReadClockSourceRate( unit, &clock, &rate ) ) &&
		( Audio_ClockScaleRate( rate, clock.Numerator, clock.Denominator, &effective ) ) &&
		( effective == unit->ClockRecoveryRate ) &&
		( Audio_Configure( unit, unit->ClockRecoveryEncoding, unit->ClockRecoveryAlt, effective, NULL ) ) &&
		( Audio_ClockRecoveryFormatMatches( unit ) ) &&
		( Audio_ClockStreamReady( unit ) ) )
	{
		unit->ClockFault = FALSE;
	}
	else
	{
		Audio_IdleAlternate( unit );
	}
}

// --

SEC_CODE void
Audio_ClockMonitor( struct AudioUnit *unit, U32 signals )
{
	struct AudioClockPath clock;

	U32 bit;
	U32 rate;
	U32 nominal;

	if ( ( ! unit->ClockPort ) || ( ! AUDIO_CLOCK_ENTITIES( unit ) ) )
	{
		return;
	}

	bit = 1U << unit->ClockPort->mp_SigBit;

	if ( ( unit->ClockDirty ) && ( ! unit->ClockFault ) )
	{
		LoseClock( unit, FALSE );
	}

	if ( ( signals & bit ) && ( GetMsg( unit->ClockPort ) ) )
	{
		unit->ClockTimerPending = FALSE;

		if ( unit->ClockFault )
		{
			RecoverClock( unit );
		}
		else if ( ( unit->Stream ) && ( ! Audio_ClockStreamReady( unit ) ) )
		{
			LoseClock( unit, ! Audio_ClockSourceReady( unit ) );
		}
		else if ( ( ! unit->Stream ) && ( unit->ClockWatch ) )
		{
			if ( ( Audio_CurrentClockPath( unit, &clock ) ) && ( Audio_ClockUsable( unit, &clock ) ) &&
				( Audio_ReadClockSourceRate( unit, &clock, &rate ) ) &&
				( Audio_ClockScaleRate( rate, clock.Numerator, clock.Denominator, &nominal ) ) && ( nominal ) )
			{
				Audio_ClockNotify( unit, AUDIO_CLOCK_READY, nominal );
			}
			else
			{
				Audio_ClockNotify( unit, AUDIO_CLOCK_LOST, 0 );
			}
		}

		if ( ( unit->Stream ) && ( ! unit->ClockFault ) )
		{
			Audio_ClockNotify( unit, AUDIO_CLOCK_READY, unit->Format.SampleRate );
		}
	}

	if ( ( ! unit->ClockTimerPending ) && ( ( unit->Stream ) || ( unit->ClockFault ) || ( unit->ClockWatch ) ) )
	{
		unit->ClockTimer->Request.io_Command = TR_ADDREQUEST;
		unit->ClockTimer->Time.Seconds = 0;
		unit->ClockTimer->Time.Microseconds = AUDIO_CLOCK_POLL_US;
		unit->ClockTimerPending = TRUE;

		SendIO( (PTR) unit->ClockTimer );
	}
}

// --
