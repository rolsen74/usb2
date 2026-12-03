
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static S32
SetClockPin( struct AudioUnit *unit, const struct AudioClockPath *clock, U16 pin )
{
	U8 value[2];
	U16 length;

	value[0] = pin;
	value[1] = pin >> 8;
	length = unit->Protocol == AUDIO_PROTOCOL_UAC4 ? 2 : 1;

	return ( Audio_EntityControl( unit, clock->Interface, clock->Selector, 0x0100, 1, FALSE, value, length ) == length );
}

// --

SEC_CODE void
Audio_ClockSelector( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioClockSelector *result )
{
	struct AudioClockPath clock;
	struct AudioClockPath current;

	U32 pin;
	U32 encoding;
	U32 rate;
	U8 alternate;
	S32 reading;

	reading = ioreq->io_Command == AUDIO_CMD_GET_CLOCK_SELECTOR;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < ( reading ? sizeof( *result ) : sizeof( pin ) ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( ( ! AUDIO_CLOCK_ENTITIES( unit ) ) || ( ! unit->Clock.HasSelector ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( unit->ReadCount ) || ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->ImplicitRunning ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	if ( ! Audio_CurrentClockPath( unit, &clock ) )
	{
		ioreq->io_Error = AUDIO_ERR_CLOCK_QUERY;

		return;
	}

	if ( reading )
	{
		result->Pins = clock.SelectorPins;
		result->Pin = clock.SelectorPin;
		result->Writable = clock.SelectorWritable;
		ioreq->io_Actual = sizeof( *result );

		return;
	}

	if ( ! clock.SelectorWritable )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	CopyMem( ioreq->io_Data, &pin, sizeof( pin ) );

	if ( ( ! pin ) || ( pin > clock.SelectorPins ) )
	{
		ioreq->io_Error = IOERR_BADADDRESS;

		return;
	}

	if ( pin == clock.SelectorPin )
	{
		ioreq->io_Actual = sizeof( pin );

		return;
	}

	encoding = unit->Format.Encoding;
	rate = unit->Format.SampleRate;
	alternate = unit->AltNr;

	if ( ! Audio_IdleAlternate( unit ) )
	{
		ioreq->io_Error = AUDIO_ERR_RATE_SETUP;

		return;
	}

	if ( ( SetClockPin( unit, &clock, pin ) ) &&
		( Audio_Configure( unit, encoding, alternate, 0 ) ) && ( Audio_CurrentClockPath( unit, &current ) ) &&
		( current.HasSelector ) && ( current.Interface == clock.Interface ) &&
		( current.Selector == clock.Selector ) && ( current.SelectorPin == pin ) )
	{
		ioreq->io_Actual = sizeof( pin );

		return;
	}

	pin = clock.SelectorPin;

	if ( ( Audio_IdleAlternate( unit ) ) &&
		( SetClockPin( unit, &clock, pin ) ) &&
		( Audio_Configure( unit, encoding, alternate, rate ) ) && ( Audio_CurrentClockPath( unit, &current ) ) &&
		( current.HasSelector ) && ( current.Interface == clock.Interface ) &&
		( current.Selector == clock.Selector ) && ( current.SelectorPin == pin ) )
	{
		ioreq->io_Error = AUDIO_ERR_RATE_SETUP;

		return;
	}

	Audio_IdleAlternate( unit );

	ioreq->io_Error = AUDIO_ERR_RATE_SETUP;
}

// --
