/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32 Audio_Manager_Open( struct DeviceManagerInterface *Self, struct IORequest *ioreq, U32 unitnr, U32 flags )
{
struct AudioBase *base;
struct AudioUnit *unit;

S32 error;
U32 index;

	base = (PTR) Self->Data.LibBase;
	unit = NULL;
	error = 0;

	ObtainSemaphore( & base->Semaphore );

	if ( unitnr == USB2_MEDIA_QUERY_UNIT )
	{
		ioreq->io_Unit = NULL;
	}
	else if ( unitnr == AUDIO_UNIT_ENDPOINT )
	{
		error = Audio_EndpointOpen( base, ioreq, & unit );
	}
	else if ( unitnr == AUDIO_UNIT_FIRST_OUTPUT )
	{
		for( index = AUDIO_PLAYBACK_UNIT_BASE; index < AUDIO_NATIVE_MAX_UNITS; index++ )
		{
			unit = base->Slots[index].Unit;

			if ( ( unit ) && ( ! unit->Detached ) &&
				( unit->Endpoint.Direction == AUDIO_ENDPOINT_OUTPUT ) &&
				( ( flags & AUDIO_OPEN_NATIVE_PCM ) || ( unit->Endpoint.DefaultFormat.Encoding == AUDIO_ENCODING_PCM_S16LE ) ) &&
				( ( unit->Endpoint.DefaultFormat.Channels == 1 ) || ( unit->Endpoint.DefaultFormat.Channels == 2 ) ) )
			{
				break;
			}

			unit = NULL;
		}
	}
	else if ( unitnr < AUDIO_NATIVE_MAX_UNITS )
	{
		unit = base->Slots[unitnr].Unit;
	}

	if ( error )
	{
		ioreq->io_Error = error;
		ioreq->io_Device = NULL;
	}
	else if ( unitnr == USB2_MEDIA_QUERY_UNIT )
	{
		base->Library.lib_OpenCnt++;
		ioreq->io_Error = 0;
	}
	else if ( ( ! unit ) || ( unit->Detached ) || ( ( ! ( flags & AUDIO_OPEN_NATIVE_PCM ) ) &&
		( unit->Endpoint.DefaultFormat.Encoding != AUDIO_ENCODING_PCM_S16LE ) ) )
	{
		AUDIO_TRACE( "open unit %lu: no registered stream\n", unitnr );

		ioreq->io_Error = IOERR_OPENFAIL;
		ioreq->io_Device = NULL;
	}
	else if ( base->Slots[unit->UnitNr].Open )
	{
		AUDIO_TRACE( "open unit %lu: already in use\n", unitnr );

		ioreq->io_Error = IOERR_UNITBUSY;
		ioreq->io_Device = NULL;
	}
	else if ( ioreq->io_Message.mn_Length < sizeof( struct IOStdReq ) )
	{
		AUDIO_TRACE( "open unit %lu: I/O request too short (%lu bytes)\n",
			unitnr, (U32) ioreq->io_Message.mn_Length );

		ioreq->io_Error = IOERR_BADLENGTH;
		ioreq->io_Device = NULL;
	}
	else
	{
		base->Library.lib_OpenCnt++;
		base->Slots[unit->UnitNr].Open = TRUE;
		base->Slots[unit->UnitNr].NoReconnect = !! ( flags & ( AUDIO_OPEN_NO_RECONNECT | AUDIO_OPEN_NATIVE_PCM ) );
		base->Slots[unit->UnitNr].PortReserved = ( unitnr == AUDIO_UNIT_ENDPOINT ) &&
			( Audio_SameEndpointID( ( (struct AudioEndpointRequest *) ioreq )->ID, unit->PortID ) );
		base->Slots[unit->UnitNr].NativePCM = !! ( flags & AUDIO_OPEN_NATIVE_PCM );
		base->Slots[unit->UnitNr].Channels = unit->Endpoint.DefaultFormat.Channels;
		ioreq->io_Unit = (PTR) &base->Slots[unit->UnitNr];
		ioreq->io_Error = 0;
	}

	ReleaseSemaphore( & base->Semaphore );

	return ( ioreq->io_Error );
}

// --
