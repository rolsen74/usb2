/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void Video_Read_Start( struct VideoUnit *unit )
{
struct USB2_IORequest *ioreq;
struct USB2_IORequest *last;

U32 index;
U32 slot;
U32 previous;
S32 gap;

	if ( ( unit->Detached ) || ( unit->BulkHalted ) || ( ! unit->ReadActive ) )
	{
		return;
	}

	for ( ;; )
	{
		slot = unit->ReadTail;
		ioreq = unit->Stream->IORequests[slot];

		if ( ( unit->ReadPending & ( 1U << slot ) ) || ( ioreq == unit->ReadReady ) )
		{
			break;
		}

		previous = ( slot + unit->ReadCount - 1 ) % unit->ReadCount;
		last = unit->Stream->IORequests[previous];

		gap = ( ! unit->ReadPending ) ||
			( ( unit->ReadPending & ( 1U << previous ) ) && ( CheckIO( (PTR) last ) ) );

		if ( ( gap ) && ( ! unit->OV534 ) && ( ! unit->BulkPayload ) )
		{
			unit->ReadGaps |= 1U << slot;
		}

		ioreq->io_Command = CMD_READ;
		ioreq->io_Data = unit->IsoBuffers.Size ? unit->IsoBuffers.Buffer[slot] : unit->Stream->Buffers[slot];
		ioreq->io_Length = unit->BulkPayload ? MIN( VIDEO_READ_SIZE, unit->PayloadSize - unit->BulkUsed ) : unit->PayloadSize;
		ioreq->io_AllowShortPackets = TRUE;
		ioreq->io_TimeOut = 5 * 1000000;
		ioreq->io_UserValue = slot;

		if ( unit->StreamAlt )
		{
			ioreq->io_Length = unit->StreamPacketSize * unit->IsoPacketCount;
			ioreq->io_IsoPacketLengths = unit->IsoPacketLengths[slot];
			ioreq->io_IsoPacketCount = unit->IsoPacketCount;
			ioreq->io_IsoFlags = unit->IsoScheduled ? ( gap ? USB2_ISO_STREAM_START : USB2_ISO_CONTINUE ) : 0;

			for ( index = 0; index < unit->IsoPacketCount; index++ )
			{
				unit->IsoPacketLengths[slot][index] = USB2_ISO_PACKET_ERROR;
			}
		}

		unit->ReadPending |= 1U << slot;
		unit->ReadTail = ( slot + 1 ) % unit->ReadCount;

		SendIO( (PTR) ioreq );
	}
}

// --
