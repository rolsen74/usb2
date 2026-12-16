
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

// Caller holds the audio base semaphore.
SEC_CODE void
Audio_CopyEndpoint( struct AudioUnit *unit, struct AudioEndpoint *entry )
{
	struct AudioUnit *match;

	CopyMem( &unit->Endpoint, entry, sizeof( *entry ) );

	if ( ! Audio_EndpointFind( unit->Base, entry->ID, &match ) )
	{
		CopyMem( unit->PortID, entry->ID, sizeof( entry->ID ) );
	}
}

// --

SEC_CODE void
Audio_EndpointList( struct AudioBase *base, struct IOStdReq *ioreq )
{
	struct AudioEndpoint entry;
	struct AudioUnit *unit;

	U32 needed;
	U32 index;
	U8 *output;
	S32 native;
	BOOL tryUSB;

	ioreq->io_Actual = 0;
	tryUSB = ioreq->io_Offset == ( AUDIO_ENDPOINT_NATIVE_VERSION | AUDIO_ENDPOINT_ENUM_TRY_USB );

	native = ( tryUSB ) || ( ioreq->io_Offset == AUDIO_ENDPOINT_NATIVE_VERSION );

	if ( ( ! native ) && ( ioreq->io_Offset != AUDIO_ENDPOINT_VERSION ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( tryUSB )
	{
		if ( ! AttemptSemaphore( & base->Semaphore ) )
		{
			ioreq->io_Error = IOERR_UNITBUSY;

			return;
		}
	}
	else
	{
		ObtainSemaphore( & base->Semaphore );
	}

	needed = 0;

	for( index = 0; index < AUDIO_NATIVE_MAX_UNITS; index++ )
	{
		unit = base->Slots[index].Unit;

		if ( ( unit ) && ( ! unit->Detached ) &&
			( ( native ) || ( unit->Endpoint.DefaultFormat.Encoding == AUDIO_ENCODING_PCM_S16LE ) ) )
		{
			needed += sizeof( entry );
		}
	}

	ioreq->io_Actual = needed;

	if ( ( needed > ioreq->io_Length ) || ( ( needed ) && ( ! ioreq->io_Data ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;
	}
	else
	{
		ioreq->io_Error = 0;
		output = ioreq->io_Data;

		for( index = 0; index < AUDIO_NATIVE_MAX_UNITS; index++ )
		{
			unit = base->Slots[index].Unit;

			if ( ( ! unit ) || ( unit->Detached ) ||
				( ( ! native ) && ( unit->Endpoint.DefaultFormat.Encoding != AUDIO_ENCODING_PCM_S16LE ) ) )
			{
				continue;
			}

			Audio_CopyEndpoint( unit, &entry );

			entry.Flags = native ? unit->Endpoint.Flags : 0;

			if ( base->Slots[index].Open )
			{
				entry.Flags |= AUDIO_ENDPOINT_BUSY;
			}

			CopyMem( & entry, output, sizeof( entry ) );

			output += sizeof( entry );
		}
	}

	ReleaseSemaphore( & base->Semaphore );
}

// --
