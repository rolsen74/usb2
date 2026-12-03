
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE struct AudioClockGate *
Audio_ClockGateObtain( struct AudioUnit *unit )
{
	struct AudioClockGate *gate;

	USB2_ID device;

	device = unit->StartMsg->Function->FKT_ID;

	ObtainSemaphore( &unit->Base->Semaphore );

	for( gate = unit->Base->ClockGates; gate; gate = gate->Next )
	{
		if ( gate->Device == device )
		{
			break;
		}
	}

	if ( ! gate )
	{
		gate = AllocVecTags( sizeof( *gate ), AVT_ClearWithValue, 0, TAG_END );

		if ( gate )
		{
			InitSemaphore( &gate->Lock );

			gate->Device = device;
			gate->Next = unit->Base->ClockGates;
			unit->Base->ClockGates = gate;
		}
	}

	if ( gate )
	{
		gate->Users++;
	}

	ReleaseSemaphore( &unit->Base->Semaphore );

	return ( gate );
}

// --

SEC_CODE void
Audio_ClockGateRelease( struct AudioUnit *unit )
{
	struct AudioClockGate *gate;
	struct AudioClockGate **link;

	gate = unit->ClockGate;

	ObtainSemaphore( &unit->Base->Semaphore );

	if ( ! --gate->Users )
	{
		for( link = &unit->Base->ClockGates; *link != gate; link = &( *link )->Next )
		{
		}

		*link = gate->Next;

		FreeVec( gate );
	}

	ReleaseSemaphore( &unit->Base->Semaphore );
}

// --

static S32
Affected( struct AudioUnit *unit, const struct AudioUnit *other, const struct AudioClockPath *clock, S32 selector )
{
	const struct AudioClockPath *path;

	U32 index;
	U16 pin;
	U8 value[3];
	U16 width;

	path = &other->Clock;
	width = other->Protocol == AUDIO_PROTOCOL_UAC4 ? 2 : 1;

	for( index = 0; index < path->SelectorCount; index++ )
	{
		if ( ( selector ) && ( path->Selectors[index] == clock->Selector ) )
		{
			return ( TRUE );
		}

		// Read sibling routes using this task's own control endpoint resource.
		if ( ( unit->Protocol != other->Protocol ) ||
			( Audio_EntityControl( unit, path->Interface, path->Selectors[index], 0x0100, 1, TRUE,
				value, width ) != width ) )
		{
			return ( TRUE );
		}

		pin = value[0] | ( width == 2 ? (U16) value[1] << 8 : 0 );

		if ( pin != path->SelectedPins[index] )
		{
			return ( TRUE );
		}
	}

	return ( ( ! selector ) && ( path->Entity == clock->Entity ) );
}

// --

SEC_CODE S32
Audio_ClockGuard( struct AudioUnit *unit, const struct AudioClockPath *clock, S32 selector, S32 prepare )
{
	struct AudioUnit *siblings[AUDIO_NATIVE_MAX_UNITS];
	struct AudioUnit *other;

	U32 index;
	U32 sibling;
	U32 count;
	U32 read;

	count = 0;

	// The per-device gate makes these sibling pointers stable after the slot lock.
	ObtainSemaphore( &unit->Base->Semaphore );

	for( index = 0; index < AUDIO_NATIVE_MAX_UNITS; index++ )
	{
		other = unit->Base->Slots[index].Unit;

		if ( ( other ) && ( other != unit ) && ( other->ClockGate == unit->ClockGate ) &&
			( ! other->Detached ) && ( other->Clock.Entity ) && ( other->Clock.Interface == clock->Interface ) )
		{
			siblings[count++] = other;
		}
	}

	ReleaseSemaphore( &unit->Base->Semaphore );

	for( sibling = 0; sibling < count; sibling++ )
	{
		other = siblings[sibling];

		if ( ! Affected( unit, other, clock, selector ) )
		{
			siblings[sibling] = NULL;

			continue;
		}

		if ( ( other->ReadActive ) || ( other->WriteCount ) || ( other->RawActive ) || ( other->ImplicitRunning ) ||
			( other->ImplicitInput ) || ( other->ImplicitOutput ) || ( other->FeedbackPending ) )
		{
			return ( FALSE );
		}

		for( read = 0; read < other->ReadSlots; read++ )
		{
			if ( other->Reads[read].Pending )
			{
				return ( FALSE );
			}
		}
	}

	for( sibling = 0; ( prepare ) && ( sibling < count ); sibling++ )
	{
		other = siblings[sibling];

		if ( ( other ) && ( other->ActiveAlt ) )
		{
			other->RateValid = FALSE;
			other->ClockDirty = TRUE;

			Signal( other->BeginPort->mp_SigTask, 1UL << other->BeginPort->mp_SigBit );

			if ( ! USB2_Ifc_SetAlt( other->Register, other->StartMsg->Interface, 0 ) )
			{
				return ( FALSE );
			}

			other->ActiveAlt = FALSE;
		}
	}

	return ( TRUE );
}

// --


SEC_CODE void
Audio_ClockInvalidatePeers( struct AudioUnit *unit, S32 shared )
{
	struct AudioUnit *other;

	U32 index;

	ObtainSemaphore( &unit->Base->Semaphore );

	for( index = 0; index < AUDIO_NATIVE_MAX_UNITS; index++ )
	{
		other = unit->Base->Slots[index].Unit;

		if ( ( ! other ) || ( other == unit ) || ( other->ClockGate != unit->ClockGate ) ||
			( other->ClockFault ) || ( other->Detached ) || ( ! other->Stream ) )
		{
			continue;
		}

		if ( ( other == unit->ImplicitInput ) || ( other == unit->ImplicitOutput ) ||
			( ( shared ) && ( other->Clock.Interface == unit->Clock.Interface ) && ( other->Clock.Entity == unit->Clock.Entity ) ) )
		{
			other->ClockDirty = TRUE;

			Signal( other->BeginPort->mp_SigTask, 1UL << other->BeginPort->mp_SigBit );
		}
	}

	ReleaseSemaphore( &unit->Base->Semaphore );
}

// --
