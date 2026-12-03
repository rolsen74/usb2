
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
Audio_IdleAlternate( struct AudioUnit *unit )
{
	unit->RateValid = FALSE;

	Audio_RawStop( unit, IOERR_ABORTED );

	Audio_Feedback_Stop( unit );

	FreeVec( unit->WriteScratch );

	unit->WriteScratch = NULL;

	if ( unit->Feedback )
	{
		USB2_EPRes_Release( unit->Feedback );

		unit->Feedback = NULL;
	}

	if ( unit->Stream )
	{
		USB2_EPRes_Release( unit->Stream );

		unit->Stream = NULL;
	}

	if ( unit->ActiveAlt )
	{
		if ( ! USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, 0 ) )
		{
			return ( FALSE );
		}

		unit->ActiveAlt = FALSE;
	}

	return ( TRUE );
}

// --

SEC_CODE void
Audio_PrimeStream( struct AudioUnit *unit )
{
	U64 length;

	length = 0;

	if ( unit->LockDelayUnits == 1 )
	{
		length = (U32) unit->LockDelay * 1000U;
	}
	else if ( unit->LockDelayUnits == 2 )
	{
		length = ( (U64) unit->LockDelay * 1000000U + unit->Format.SampleRate - 1 ) / unit->Format.SampleRate;
	}

	unit->LockIntervals = ( length + unit->IntervalUS - 1 ) / unit->IntervalUS;
}

// --

static S32
SelectAlternate( struct AudioUnit *unit, U32 rate, const struct IOStdReq *ioreq )
{
	if ( Audio_ClockEffectiveRate( unit, unit->ClockOriginalSourceRate ) != rate )
	{
		return ( Audio_ClockSetRate( unit, rate, ioreq ) );
	}

	return ( ( Audio_ValidAlternate( unit ) ) &&
		( USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, unit->AltNr ) ) );
}

// --

static S32
SelectClockAlternate( struct AudioUnit *unit, U32 preferred, const struct IOStdReq *ioreq )
{
	struct AudioEndpoint rates;

	U32 index;
	U32 initial;

	initial = unit->Format.SampleRate;

	if ( SelectAlternate( unit, initial, ioreq ) )
	{
		return ( TRUE );
	}

	if ( ( preferred ) || ( ! unit->Clock.Writable ) || ( ! ( unit->StreamControls & 4 ) ) )
	{
		return ( FALSE );
	}

	Audio_ClockRanges( unit );

	Audio_ClockEndpointRates( unit, &rates );

	for( index = 1; index < rates.RateCount; index++ )
	{
		if ( ( ! Audio_IdleAlternate( unit ) ) || ( ! Audio_ClockRestore( unit ) ) )
		{
			return ( FALSE );
		}

		if ( SelectAlternate( unit, rates.Rates[index], ioreq ) )
		{
			unit->Format.SampleRate = rates.Rates[index];

			return ( TRUE );
		}
	}

	if ( Audio_IdleAlternate( unit ) )
	{
		Audio_ClockRestore( unit );
	}

	return ( FALSE );
}

// --

static S32
VerifyCaptureFormat( struct AudioUnit *unit, U32 requested )
{
	U8 value[8];
	U32 length;
	U32 index;
	U64 format;

	if ( ( unit->Protocol == AUDIO_PROTOCOL_UAC4 ) || ( ! ( unit->EndPoint & EPADR_Dir_Mask ) ) ||
		( ! ( unit->StreamFormats & ( unit->StreamFormats - 1 ) ) ) )
	{
		return ( TRUE );
	}

	length = ( unit->Protocol == AUDIO_PROTOCOL_UAC3 ) ? 8 : 4;

	if ( Audio_EntityControl( unit, unit->InterfaceNr, 0, 0x0300, 1, TRUE, value, length ) != length )
	{
		return ( FALSE );
	}

	format = 0;

	for( index = 0; index < length; index++ )
	{
		format |= (U64) value[index] << ( 8 * index );
	}

	if ( format == unit->StreamFormatCode )
	{
		return ( TRUE );
	}

	// A wildcard may accept the alternate's observed signed/unsigned PCM8 mode.
	if ( ( ! requested || requested == AUDIO_ENCODING_INTEGER_DEFAULT ) && ( unit->Format.BitsPerSample == 8 ) && ( unit->StreamFormats & format ) &&
		( format == 1 || format == 2 ) )
	{
		unit->Format.Encoding = format == 1 ? AUDIO_ENCODING_PCM_S8 : AUDIO_ENCODING_PCM_U8;
		unit->StreamFormatCode = format;

		return ( TRUE );
	}

	return ( FALSE );
}

// --

static S32
Audio_Activate( struct AudioUnit *unit, U32 encoding, U32 preferred, const struct IOStdReq *ioreq )
{
	AUDIO_TRACE( "interface %lu alt %lu endpoint $%02lx, %lu Hz, packet %lu bytes, interval %lu us\n",
		(U32) unit->InterfaceNr, (U32) unit->AltNr, (U32) unit->EndPoint,
		unit->Format.SampleRate, unit->PacketBytes, unit->IntervalUS );

	if ( ( unit->BADD ) && ( ! Audio_BADD_Wake( unit ) ) )
	{
		return ( FALSE );
	}

	if ( AUDIO_CLOCK_ENTITIES( unit ) )
	{
		if ( ! SelectClockAlternate( unit, preferred, ioreq ) )
		{
			return ( FALSE );
		}
	}
	else if ( ! USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, unit->AltNr ) )
	{
		AUDIO_TRACE( "interface %lu could not select alt %lu\n", (U32) unit->InterfaceNr, (U32) unit->AltNr );

		return ( FALSE );
	}

	unit->ActiveAlt = TRUE;

	if ( ( AUDIO_CLOCK_ENTITIES( unit ) ) && ( Audio_ClockRate( unit ) != unit->Format.SampleRate ) )
	{
		AUDIO_TRACE( "interface %lu clock rate changed after selecting the alternate setting\n", (U32) unit->InterfaceNr );

		return ( FALSE );
	}

	if ( ! VerifyCaptureFormat( unit, encoding ) )
	{
		return ( FALSE );
	}

	unit->RatePending = ( unit->FrequencyControl ) && ( unit->EndPoint & EPADR_Dir_Mask ) &&
		( unit->RateDescriptor[unit->RateIndex] == 1 );

	if ( ( unit->SingleSplitRate ) && ( Audio_Frequency( unit, unit->SingleSplitRate, ioreq ) ) )
	{
		unit->Format.SampleRate = unit->SingleSplitRate;
	}
	else if ( ( ! unit->RatePending ) && ( ! Audio_Frequency( unit, unit->Format.SampleRate, ioreq ) ) )
	{
		AUDIO_TRACE( "interface %lu sample rate setup failed\n", (U32) unit->InterfaceNr );

		return ( FALSE );
	}

	Audio_PrimeStream( unit );

	unit->RateValid = TRUE;

	unit->Stream = USB2_EPRes_ObtainTags( unit->Register,
		USB2Tag_EPRes_InterfaceNr, unit->InterfaceNr,
		USB2Tag_EPRes_EndPointNr, unit->EndPoint,
		USB2Tag_EPRes_BufferSize, unit->PacketBytes * unit->PacketCount,
		USB2Tag_EPRes_NrOfIORequest, ( unit->EndPoint & EPADR_Dir_Mask ) ? unit->ReadSlots : AUDIO_USB_REQUESTS,
		USB2Tag_EPRes_AllowShortPackets, TRUE,
		TAG_END
	);

	if ( ! unit->Stream )
	{
		AUDIO_TRACE( "interface %lu could not obtain endpoint $%02lx\n", (U32) unit->InterfaceNr, (U32) unit->EndPoint );

		return ( FALSE );
	}

	if ( ( ! ( unit->EndPoint & EPADR_Dir_Mask ) ) && ( AudioPCM_SampleBytes( unit->Format.Encoding ) ) &&
		( ( unit->FeedbackEndpoint ) || ( unit->ImplicitAddress ) ) )
	{
		unit->WriteScratch = AllocVecTags( unit->PacketBytes, TAG_END );

		if ( ! unit->WriteScratch )
		{
			return ( FALSE );
		}
	}

	if ( unit->FeedbackEndpoint )
	{
		unit->Feedback = USB2_EPRes_ObtainTags( unit->Register,
			USB2Tag_EPRes_InterfaceNr, unit->InterfaceNr,
			USB2Tag_EPRes_EndPointNr, unit->FeedbackEndpoint,
			USB2Tag_EPRes_BufferSize, unit->FeedbackBytes,
			USB2Tag_EPRes_NrOfIORequest, 1,
			USB2Tag_EPRes_AllowShortPackets, TRUE,
			TAG_END
		);

		if ( ! unit->Feedback )
		{
			USB2_EPRes_Release( unit->Stream );

			unit->Stream = NULL;

			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

SEC_CODE S32
Audio_Configure( struct AudioUnit *unit, U32 encoding, U8 alternate, U32 rate, const struct IOStdReq *ioreq )
{
	U32 confirmations;

	if ( ! Audio_IdleAlternate( unit ) )
	{
		return ( FALSE );
	}

	unit->ParseNext = NULL;
	unit->ClockProbes = 0;
	unit->ClockRangeCount = 0;
	confirmations = 0;

	while( ( confirmations < AUDIO_CLOCK_PROBE_LIMIT ) &&
		( ( ! ioreq ) || ( unit->Protocol != AUDIO_PROTOCOL_UAC4 ) || ( ! ( ioreq->io_Flags & AUDIO_IO_ABORT ) ) ) &&
		( Audio_Parse( unit, encoding, alternate, rate ) ) )
	{
		if ( unit->UnitNr < AUDIO_NATIVE_MAX_UNITS )
		{
			if ( ( unit->EndPoint & EPADR_Dir_Mask ? AUDIO_ENDPOINT_INPUT : AUDIO_ENDPOINT_OUTPUT ) != unit->Endpoint.Direction )
			{
				continue;
			}
		}

		if ( ( unit->ClockFault ) && ( ( ! ioreq ) || ( ioreq->io_Command == AUDIO_CMD_SET_RATE ) ) &&
			( ! Audio_ClockRecoveryFormatMatches( unit ) ) )
		{
			continue;
		}

		if ( AUDIO_CLOCK_ENTITIES( unit ) )
		{
			confirmations++;
		}

		if ( ( Audio_Activate( unit, encoding, rate, ioreq ) ) &&
			( ( ! unit->ClockFault ) || ( Audio_ClockStreamReady( unit ) ) ) )
		{
			if ( AUDIO_CLOCK_ENTITIES( unit ) )
			{
				Audio_ClockRanges( unit );
			}

			return ( TRUE );
		}

		if ( ! Audio_IdleAlternate( unit ) )
		{
			break;
		}

		if ( ( AUDIO_CLOCK_ENTITIES( unit ) ) && ( Audio_ClockEffectiveRate( unit, unit->ClockOriginalSourceRate ) != unit->Format.SampleRate ) )
		{
			if ( ! Audio_ClockRestore( unit ) )
			{
				break;
			}

			unit->ClockProbes = 0;
		}
	}

	return ( FALSE );
}

// --
