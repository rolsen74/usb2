/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE struct AudioUnit *
Audio_Alloc( struct AudioContext *ctx, struct USB2_DriverMessage *msg )
{
struct AudioUnit *unit;
struct AudioBase *base;
struct USB2_EPResource *control;
struct USB2UnitIdentity identity;
struct USB2UnitSearch search;
struct AudioSlot *slot;

U32 index;
U32 limit;
U32 selected;

	base = ctx->Device;
	unit = AllocVecTags( sizeof( struct AudioUnit ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! unit )
	{
		AUDIO_TRACE( "could not allocate audio unit\n" );

		return ( NULL );
	}

	unit->Context = ctx;
	unit->Base = base;
	unit->StartMsg = msg;
	unit->UnitNr = AUDIO_NATIVE_MAX_UNITS;
	unit->InterfaceNr = msg->InterfaceDescriptor->InterfaceNumber;
	unit->Protocol = msg->InterfaceDescriptor->InterfaceProtocol;

	unit->BeginPort = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! unit->BeginPort )
	{
		AUDIO_TRACE( "could not allocate audio request port\n" );

		goto bailout;
	}

	unit->Register = USB2_Reg_RegisterTags(
		USB2Tag_Reg_DriverMessage, msg,
		USB2Tag_Reg_Title, "USB Audio",
		TAG_END
	);

	if ( ! unit->Register )
	{
		AUDIO_TRACE( "interface %lu registration failed\n", (U32) unit->InterfaceNr );

		goto bailout;
	}

	control = unit->Register->Res_Control;

	if ( ( ! control ) || ( ! control->SetupData ) || ( ! control->IORequests ) || ( ! control->IORequests[0] ) ||
		( control->IORequests[0]->io_Message.mn_Length < sizeof( struct USB2_IORequest ) ) )
	{
		AUDIO_TRACE( "interface %lu missing control endpoint or isochronous request fields\n", (U32) unit->InterfaceNr );

		goto bailout;
	}

	if ( ( ! Audio_Configure( unit, AUDIO_ENCODING_PCM_S16LE, 0, 0 ) ) &&
		( ! Audio_Configure( unit, 0, 0, 0 ) ) )
	{
		AUDIO_TRACE( "interface %lu has no usable PCM alternate setting\n", (U32) unit->InterfaceNr );

		goto bailout;
	}

	unit->DefaultAlt = unit->AltNr;

	Audio_EndpointInit( unit );

	unit->Endpoint.Flags = Audio_ProbeEncodings( unit );

	USB2_ReadUnitIdentity( &identity, msg, !! ( unit->EndPoint & EPADR_Dir_Mask ) );

	ObtainSemaphore( & base->Semaphore );

	if ( unit->Format.Encoding == AUDIO_ENCODING_PCM_S16LE )
	{
		index = ( unit->EndPoint & EPADR_Dir_Mask ) ? 0 : AUDIO_PLAYBACK_UNIT_BASE;
		limit = index ? AUDIO_MAX_UNITS : AUDIO_PLAYBACK_UNIT_BASE;
	}
	else
	{
		index = ( unit->EndPoint & EPADR_Dir_Mask ) ? AUDIO_NATIVE_INPUT_BASE : AUDIO_NATIVE_OUTPUT_BASE;
		limit = ( unit->EndPoint & EPADR_Dir_Mask ) ? AUDIO_NATIVE_OUTPUT_BASE : AUDIO_NATIVE_MAX_UNITS;
	}

	USB2_InitUnitSearch( &search, AUDIO_NATIVE_MAX_UNITS );

	for ( ; index < limit; index++ )
	{
		slot = &base->Slots[index];

		if ( ! slot->Unit )
		{
			USB2_ConsiderUnit( &search, &slot->Identity, &identity, index, slot->Open );
		}
	}

	selected = USB2_SelectUnit( &search );

	if ( selected < AUDIO_NATIVE_MAX_UNITS )
	{
		slot = &base->Slots[selected];

		CopyMem( &identity, &slot->Identity, sizeof( identity ) );

		slot->Unit = unit;
		unit->UnitNr = selected;
		unit->Endpoint.LegacyUnit = selected;
		if ( ( slot->Open ) && ( ! slot->OpenDetached ) && ( slot->Channels != unit->Format.Channels ||
			unit->Format.Encoding != AUDIO_ENCODING_PCM_S16LE ) )
		{
			slot->OpenDetached = TRUE;
		}

		unit->ReconnectRate = ( slot->Open && ! slot->OpenDetached ) ? slot->Rate : 0;
	}

	ReleaseSemaphore( & base->Semaphore );

	if ( unit->UnitNr == AUDIO_NATIVE_MAX_UNITS )
	{
		AUDIO_TRACE( "no free audio units\n" );

		goto bailout;
	}

	return ( unit );

bailout:
	Audio_Free( unit );

	return ( NULL );
}

// --
