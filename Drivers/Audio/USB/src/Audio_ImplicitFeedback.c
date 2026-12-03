
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Audio_ImplicitMatches( const struct AudioImplicitSource *source, const struct AudioClockPath *clock,
	U8 endpoint, S32 implicit )
{
	if ( source->Endpoint != EPADR_Dir_Mask )
	{
		return ( source->Endpoint == endpoint );
	}

	return ( ( implicit ) && ( source->Interface == clock->Interface ) && ( source->Entity == clock->Entity ) &&
		( source->Numerator == clock->Numerator ) && ( source->Denominator == clock->Denominator ) );
}

// --

SEC_CODE void
Audio_ProbeImplicit( struct AudioUnit *unit )
{
	struct AudioImplicitSource *sources;
	struct AudioImplicitSource *source;
	struct AudioUnit *probe;

	U32 count;
	U32 size;

	if ( ( unit->Endpoint.Direction != AUDIO_ENDPOINT_INPUT ) || ( unit->BADD ) )
	{
		return;
	}

	if ( USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_ConfigSize,
		&size, sizeof( size ) ) != sizeof( size ) )
	{
		return;
	}

	// Each stream alternate needs at least an interface descriptor and an endpoint descriptor.
	size = MIN( 255U, size / 16U );

	probe = AllocVecTags( sizeof( *probe ), TAG_END );

	sources = AllocVecTags( size * sizeof( *sources ), TAG_END );

	if ( ( probe ) && ( sources ) )
	{
		CopyMem( unit, probe, sizeof( *probe ) );

		probe->ParseNext = NULL;
		probe->ClockProbes = 0;
		count = 0;

		while( ( count < size ) && ( Audio_Parse( probe, 0, 0, 0 ) ) )
		{
			if ( ( ! ( probe->EndPoint & EPADR_Dir_Mask ) ) ||
				( ( AUDIO_CLOCK_ENTITIES( unit ) ) && ( ! probe->ImplicitSource ) ) )
			{
				continue;
			}

			source = &sources[count++];
			source->Endpoint = probe->EndPoint;
			source->Interface = probe->Clock.Interface;
			source->Entity = probe->Clock.Entity;
			source->Numerator = probe->Clock.Numerator;
			source->Denominator = probe->Clock.Denominator;
		}

		if ( count )
		{
			unit->ImplicitSources = sources;
			unit->ImplicitSourceCount = count;
			sources = NULL;
		}
	}

	FreeVec( sources );

	FreeVec( probe );
}

// --

SEC_CODE S32
Audio_ImplicitAvailable( const struct AudioUnit *unit, U32 size, U8 address )
{
	const U8 *data;

	U32 length;
	S32 stream;

	data = (PTR) unit->StartMsg->ConfigDescriptors;
	stream = FALSE;

	while( size >= 2 )
	{
		length = data[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			return ( FALSE );
		}

		if ( ( data[1] == DSCTYPE_Interface ) && ( length >= 9 ) )
		{
			stream = ( data[2] != unit->InterfaceNr ) && ( data[3] ) &&
				( data[5] == USBCLASS_Audio ) && ( data[6] == 2 ) && ( data[7] == unit->Protocol );
		}
		else if ( ( stream ) && ( data[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) &&
			( data[2] & EPADR_Dir_Mask ) && ( ( data[3] & 3 ) == EPATT_Type_Isochronous ) )
		{
			if ( ( address == data[2] ) || ( ( address == EPADR_Dir_Mask ) && ( ( data[3] & 0x30 ) == 0x20 ) ) )
			{
				return ( TRUE );
			}
		}

		data += length;
		size -= length;
	}

	return ( FALSE );
}

// --

SEC_CODE S32
Audio_ImplicitRate( struct AudioUnit *unit )
{
	struct AudioUnit *input;
	struct AudioUnit *candidate;
	const struct AudioImplicitSource *source;

	U32 index;
	U32 entry;
	U32 rate;
	U32 nominal;
	U32 tolerance;

	ObtainSemaphore( &unit->Base->Semaphore );

	input = unit->ImplicitInput;

	if ( ! input )
	{
		candidate = NULL;

		for( index = 0; index < AUDIO_NATIVE_MAX_UNITS; index++ )
		{
			input = unit->Base->Slots[index].Unit;

			if ( ( ! input ) || ( input->Detached ) || ( input->ImplicitOutput ) ||
				( input->Endpoint.Direction != AUDIO_ENDPOINT_INPUT ) || ( input->Protocol != unit->Protocol ) ||
				( input->StartMsg->Function->FKT_ID != unit->StartMsg->Function->FKT_ID ) )
			{
				continue;
			}

			for( entry = 0; entry < input->ImplicitSourceCount; entry++ )
			{
				source = &input->ImplicitSources[entry];

				if ( unit->ImplicitAddress == EPADR_Dir_Mask ?
					( ( source->Interface == unit->Clock.Interface ) && ( source->Entity == unit->Clock.Entity ) &&
					  ( source->Numerator == unit->Clock.Numerator ) && ( source->Denominator == unit->Clock.Denominator ) ) :
					( source->Endpoint == unit->ImplicitAddress ) )
				{
					break;
				}
			}

			if ( entry == input->ImplicitSourceCount )
			{
				continue;
			}

			if ( candidate )
			{
				candidate = NULL;

				break;
			}

			candidate = input;
		}

		if ( candidate )
		{
			unit->ImplicitInput = candidate;
			candidate->ImplicitOutput = unit;
			candidate->ImplicitTarget = unit->Format.SampleRate;
			candidate->ImplicitRequest.Endpoint = unit->ImplicitAddress;
			candidate->ImplicitRequest.Interface = unit->Clock.Interface;
			candidate->ImplicitRequest.Entity = unit->Clock.Entity;
			candidate->ImplicitRequest.Numerator = unit->Clock.Numerator;
			candidate->ImplicitRequest.Denominator = unit->Clock.Denominator;

			Signal( candidate->BeginPort->mp_SigTask, 1UL << candidate->BeginPort->mp_SigBit );
		}
	}

	rate = unit->ImplicitRate;
	unit->ImplicitRate = 0;
	input = unit->ImplicitFailed ? NULL : unit->ImplicitInput;

	ReleaseSemaphore( &unit->Base->Semaphore );

	nominal = ( (U64) unit->Format.SampleRate << 16 ) / 1000U;
	tolerance = nominal / 100U;

	if ( ( rate >= nominal - tolerance ) && ( rate <= nominal + tolerance ) )
	{
		if ( ! unit->FeedbackRate )
		{
			unit->FeedbackPhase = ( (U64) unit->WritePhase << 19 ) / 1000000U;
		}

		unit->FeedbackRate = rate;
		unit->FeedbackAge = 0;
	}

	return ( input != NULL );
}

// --

SEC_CODE void
Audio_ImplicitService( struct AudioUnit *unit )
{
	struct AudioImplicitSource source;
	struct AudioUnit *output;

	U32 wanted;
	S32 open;
	S32 matches;
	S32 ready;

	if ( ( unit->Endpoint.Direction != AUDIO_ENDPOINT_INPUT ) || ( unit->ClockFault ) )
	{
		return;
	}

	ObtainSemaphore( &unit->Base->Semaphore );

	output = unit->ImplicitOutput;
	wanted = unit->ImplicitTarget;
	open = ( unit->Base->Slots[unit->UnitNr].Open ) && ( ! unit->Base->Slots[unit->UnitNr].OpenDetached );

	source = unit->ImplicitRequest;

	ReleaseSemaphore( &unit->Base->Semaphore );

	if ( ! output )
	{
		if ( ( unit->ImplicitRunning ) && ( ! open ) )
		{
			Audio_Read_Stop( unit );

			Audio_IdleAlternate( unit );
		}

		unit->ImplicitRunning = FALSE;

		return;
	}

	matches = ( unit->Stream ) && ( unit->Format.Encoding != AUDIO_ENCODING_USB_PACKETS ) && ( unit->Format.SampleRate == wanted ) &&
		( Audio_ImplicitMatches( &source, &unit->Clock, unit->EndPoint, unit->ImplicitSource ) );

	if ( ( ! matches ) && ( ! unit->ReadCount ) && ( ( ! unit->Stream ) || ( ! open ) ) )
	{
		unit->ImplicitFilter = &source;

		matches = Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, 0, wanted, NULL );

		unit->ImplicitFilter = NULL;
	}

	ready = ( matches ) && ( Audio_Read_Prepare( unit ) );

	ObtainSemaphore( &unit->Base->Semaphore );

	unit->ImplicitRunning = ( ready ) && ( unit->ImplicitOutput == output );

	if ( ( ! ready ) && ( unit->ImplicitOutput == output ) )
	{
		output->ImplicitFailed = TRUE;

		Signal( output->BeginPort->mp_SigTask, 1UL << output->BeginPort->mp_SigBit );
	}

	ReleaseSemaphore( &unit->Base->Semaphore );

	if ( ( ! unit->ImplicitRunning ) && ( ! open ) && ( unit->Stream ) )
	{
		Audio_Read_Stop( unit );

		Audio_IdleAlternate( unit );
	}
}

// --

SEC_CODE void
Audio_ImplicitPublish( struct AudioUnit *unit, U32 bytes )
{
	U32 frames;
	U32 rate;

	frames = bytes / Audio_StreamFrameBytes( &unit->Format );
	rate = ( (U64) frames * 1000U << 16 ) / ( unit->PacketCount * unit->IntervalUS );

	ObtainSemaphore( &unit->Base->Semaphore );

	if ( ( unit->ImplicitOutput ) && ( unit->ImplicitTarget == unit->Format.SampleRate ) &&
		( Audio_ImplicitMatches( &unit->ImplicitRequest, &unit->Clock, unit->EndPoint, unit->ImplicitSource ) ) )
	{
		unit->ImplicitOutput->ImplicitRate = rate;
	}

	ReleaseSemaphore( &unit->Base->Semaphore );
}

// --

SEC_CODE void
Audio_ImplicitDisconnect( struct AudioUnit *unit )
{
	struct AudioUnit *input;
	struct AudioUnit *output;

	ObtainSemaphore( &unit->Base->Semaphore );

	input = unit->ImplicitInput;
	output = unit->ImplicitOutput;

	if ( input )
	{
		input->ImplicitOutput = NULL;
		input->ImplicitTarget = 0;

		if ( ! input->Detached )
		{
			Signal( input->BeginPort->mp_SigTask, 1UL << input->BeginPort->mp_SigBit );
		}
	}

	if ( output )
	{
		output->ImplicitInput = NULL;
		output->ImplicitRate = 0;
	}

	unit->ImplicitInput = NULL;
	unit->ImplicitOutput = NULL;
	unit->ImplicitRate = 0;
	unit->ImplicitTarget = 0;
	unit->ImplicitFailed = FALSE;

	ReleaseSemaphore( &unit->Base->Semaphore );
}

// --
