
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <devices/usb2pcm.h>

// --

SEC_CODE void
Audio_Write_Account( struct AudioUnit *unit, U32 slot )
{
	struct USB2_IORequest *ioreq;
	struct AudioWriteBatch *batch;
	struct AudioWrite *write;

	const U8 *payload;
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
	U32 peak;
	U32 masterPeak;
	U32 sample;
	U32 header;
	BOOL metered;

	ioreq = unit->Stream->IORequests[slot];
	batch = &unit->WriteBatches[slot];
	framesize = Audio_StreamFrameBytes( &unit->Format );
	reported = 0;
	available = ioreq->io_Actual;
	gap = ioreq->io_Offset;
	header = unit->ControlBytes ? 4 : 0;
	metered = ( ! ioreq->io_Error ) && ( AudioPCM_SampleBytes( unit->Format.Encoding ) );
	peak = 0;
	masterPeak = 0;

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

		actual -= MIN( actual, header );

		wire = batch->Payload[packet];

		if ( ( metered ) && ( source ) && ( MIN( actual, wire ) >= framesize ) )
		{
			payload = (const U8 *) ioreq->io_Data + packet * unit->PacketBytes + header;

			sample = AudioPCM_Peak( &unit->Format, payload, MIN( actual, wire ) );

			peak = MAX( peak, sample );
			masterPeak = MAX( masterPeak, batch->DeviceAttenuated ? batch->MasterPeak[packet] : sample );
		}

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

	if ( metered )
	{
		Audio_EndpointPeak( unit, peak );

		USB2_Attr_Set( 0, USB2Tag_Attr_AudioPlaybackPeak, &masterPeak, sizeof( masterPeak ) );
	}
}

// --
