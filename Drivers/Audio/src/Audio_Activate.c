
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

static S32
Audio_Activate( struct AudioUnit *unit )
{
	AUDIO_TRACE( "interface %lu alt %lu endpoint $%02lx, %lu Hz, packet %lu bytes, interval %lu us\n",
		(U32) unit->InterfaceNr, (U32) unit->AltNr, (U32) unit->EndPoint,
		unit->Format.SampleRate, unit->PacketBytes, unit->IntervalUS );

	if ( ( unit->Protocol == AUDIO_PROTOCOL_UAC2 ) && ( unit->ClockOriginalRate != unit->Format.SampleRate ) )
	{
		if ( ! Audio_ClockSetRate( unit, unit->Format.SampleRate ) )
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

	if ( ( unit->Protocol == AUDIO_PROTOCOL_UAC2 ) && ( Audio_ClockRate( unit ) != unit->Format.SampleRate ) )
	{
		AUDIO_TRACE( "interface %lu clock rate changed after selecting the alternate setting\n", (U32) unit->InterfaceNr );

		return ( FALSE );
	}

	unit->RatePending = ( unit->FrequencyControl ) && ( unit->EndPoint & EPADR_Dir_Mask ) &&
		( unit->RateDescriptor[7] == 1 );

	if ( ( unit->SingleSplitRate ) && ( Audio_Frequency( unit, unit->SingleSplitRate ) ) )
	{
		unit->Format.SampleRate = unit->SingleSplitRate;
	}
	else if ( ( ! unit->RatePending ) && ( ! Audio_Frequency( unit, unit->Format.SampleRate ) ) )
	{
		AUDIO_TRACE( "interface %lu sample rate setup failed\n", (U32) unit->InterfaceNr );

		return ( FALSE );
	}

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
Audio_Configure( struct AudioUnit *unit, U32 encoding, U8 alternate, U32 rate )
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

	while( ( confirmations < AUDIO_CLOCK_PROBE_LIMIT ) && ( Audio_Parse( unit, encoding, alternate, rate ) ) )
	{
		if ( unit->UnitNr < AUDIO_NATIVE_MAX_UNITS )
		{
			if ( ( unit->EndPoint & EPADR_Dir_Mask ? AUDIO_ENDPOINT_INPUT : AUDIO_ENDPOINT_OUTPUT ) != unit->Endpoint.Direction )
			{
				continue;
			}
		}

		if ( unit->Protocol == AUDIO_PROTOCOL_UAC2 )
		{
			confirmations++;
		}

		if ( Audio_Activate( unit ) )
		{
			if ( unit->Protocol == AUDIO_PROTOCOL_UAC2 )
			{
				Audio_ClockRanges( unit );
			}

			return ( TRUE );
		}

		if ( ! Audio_IdleAlternate( unit ) )
		{
			break;
		}

		if ( ( unit->Protocol == AUDIO_PROTOCOL_UAC2 ) && ( unit->ClockOriginalRate != unit->Format.SampleRate ) &&
			( Audio_ClockRate( unit ) != unit->ClockOriginalRate ) )
		{
			if ( ( ! Audio_ClockProgram( unit, unit->ClockOriginalRate ) ) ||
				( Audio_ClockRate( unit ) != unit->ClockOriginalRate ) )
			{
				break;
			}

			unit->ClockProbes = 0;
		}
	}

	return ( FALSE );
}

// --
