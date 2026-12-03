
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Audio_Write_Account( struct AudioUnit *unit, U32 slot )
{
	struct USB2_IORequest *ioreq;
	struct AudioWriteBatch *batch;
	struct AudioWrite *write;

	U32 framesize;
	U32 available;
	U32 reported;
	U32 actual;
	U32 bytes;
	U32 wire;
	U32 source;
	U32 packet;
	U32 request;
	U32 index;
	U32 gap;

	ioreq = unit->Stream->IORequests[slot];
	batch = &unit->WriteBatches[slot];
	framesize = Audio_StreamFrameBytes( &unit->Format );
	reported = 0;
	available = ioreq->io_Actual;
	gap = ioreq->io_Offset;

	for( packet = 0; packet < ioreq->io_IsoPacketCount; packet++ )
	{
		if ( batch->Lengths[packet] != USB2_ISO_PACKET_ERROR )
		{
			reported += MIN( batch->Wire[packet], batch->Lengths[packet] );
		}
	}

	for( packet = 0; packet < ioreq->io_IsoPacketCount; packet++ )
	{
		wire = batch->Wire[packet];

		if ( reported == ioreq->io_Actual )
		{
			actual = ( batch->Lengths[packet] == USB2_ISO_PACKET_ERROR ) ? 0 : MIN( wire, batch->Lengths[packet] );
		}
		else
		{
			// Controllers without packet results can only report aggregate progress.
			actual = MIN( wire, available );
			available -= actual;
		}

		source = 0;

		for( index = 0; index < AUDIO_WRITE_REQUESTS; index++ )
		{
			source += batch->Source[packet][index];
		}

		if ( unit->ControlBytes )
		{
			actual -= MIN( actual, 4 );
		}

		wire = batch->Payload[packet];
		actual = wire ? (U64) MIN( actual, wire ) * source / wire : 0;
		actual -= actual % framesize;

		for( request = 0; request < unit->WriteCount; request++ )
		{
			index = ( unit->WriteHead + request ) % AUDIO_WRITE_REQUESTS;
			bytes = batch->Source[packet][index];

			if ( bytes )
			{
				write = &unit->Writes[index];
				write->Done += bytes;
				write->Actual += MIN( actual, bytes );
				actual -= MIN( actual, bytes );
				write->GapUS += MIN( gap, ~0U - write->GapUS );
				gap = 0;
			}
		}
	}

	batch->Owners = 0;
}

// --
