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
Audio_Read_Buffered( struct AudioUnit *unit )
{
	struct IOStdReq *read;
	struct AudioReadBatch *batch;

	U32 packet;
	U32 offset;
	U32 length;
	U32 missed;

	while( ( unit->ReadActive ) && ( unit->ReadCount ) )
	{
		read = unit->ReadActive;
		batch = &unit->Reads[unit->ReadHead];

		if ( batch->Pending )
		{
			break;
		}

		if ( batch->Error )
		{
			Audio_Read_Reply( unit, batch->Error );

			Audio_Read_Stop( unit );

			return;
		}

		missed = 0;

		if ( ( batch->Packet == 0 ) && ( ! batch->Offset ) && ( ! batch->GapBefore ) && ( ! unit->LockIntervals ) )
		{
			if ( batch->Bytes )
			{
				unit->EmptyBatches = 0;
				unit->EmptyFailedPackets = 0;
			}
			else
			{
				unit->EmptyBatches++;
				unit->EmptyFailedPackets += batch->Missed;

				if ( unit->EmptyBatches >= AUDIO_EMPTY_BATCH_LIMIT )
				{
					Audio_Read_Reply( unit, ( unit->EmptyFailedPackets == unit->EmptyBatches * unit->PacketCount ) ?
						AUDIO_ERR_NO_PACKETS : AUDIO_ERR_NO_SAMPLES );

					Audio_Read_Stop( unit );

					return;
				}
			}
		}

		if ( batch->GapBefore )
		{
			batch->GapBefore = FALSE;
			unit->ReadDiscontinuity = TRUE;
		}
		else
		{
			while( ( batch->Packet < unit->PacketCount ) && ( unit->DataUsed < read->io_Length ) )
			{
				if ( unit->LockIntervals )
				{
					unit->LockIntervals--;
					batch->Packet++;

					continue;
				}

				packet = batch->PacketLengths[batch->Packet];

				if ( packet == USB2_ISO_PACKET_ERROR )
				{
					do
					{
						batch->Packet++;
						missed++;
					}
					while( ( batch->Packet < unit->PacketCount ) &&
						( batch->PacketLengths[batch->Packet] == USB2_ISO_PACKET_ERROR ) );

					unit->ReadDiscontinuity = TRUE;

					break;
				}

				length = MIN( packet - batch->Offset, read->io_Length - unit->DataUsed );

				if ( length )
				{
					offset = batch->Packet * unit->PacketBytes + batch->Offset;

					CopyMem( (U8 *) unit->Stream->Buffers[unit->ReadHead] + offset,
						(U8 *) read->io_Data + unit->DataUsed, length );

					unit->DataUsed += length;
					batch->Offset += length;
				}

				if ( batch->Offset == packet )
				{
					batch->Packet++;
					batch->Offset = 0;
				}
			}
		}

		if ( batch->Packet == unit->PacketCount )
		{
			unit->ReadHead = ( unit->ReadHead + 1 ) % unit->ReadSlots;
			unit->ReadCount--;
		}

		if ( ( unit->DataUsed == read->io_Length ) || ( unit->ReadDiscontinuity ) )
		{
			if ( read->io_Command == AUDIO_CMD_READ_TIMED )
			{
				read->io_Offset = missed * unit->IntervalUS;
			}

			if ( ( ! unit->ReadCount ) && ( ! unit->ImplicitRunning ) )
			{
				unit->ReadStarved = TRUE;

				Audio_Feedback_Stop( unit );
			}

			if ( Audio_Read_Reply( unit, 0 ) == IOERR_ABORTED )
			{
				Audio_Read_Stop( unit );

				return;
			}
		}
	}
}

// --

static void
Audio_Read_Complete( struct AudioUnit *unit, struct USB2_IORequest *ioreq, struct AudioReadBatch *batch )
{
	U32 framesize;
	U32 raw;
	U32 index;
	U32 packet;

	batch->Pending = FALSE;
	batch->Error = ioreq->io_Error;
	batch->Bytes = 0;
	batch->Packet = 0;
	batch->Offset = 0;
	batch->Missed = 0;

	if ( batch->Error )
	{
		AUDIO_TRACE( "unit %lu endpoint $%02lx read failed, USB error %ld, bytes %lu\n",
			unit->UnitNr, (U32) unit->EndPoint, (S32) batch->Error, ioreq->io_Actual );

		return;
	}

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < unit->PacketBytes * unit->PacketCount ) )
	{
		batch->Error = IOERR_BADLENGTH;

		return;
	}

	framesize = Audio_StreamFrameBytes( & unit->Format );
	raw = 0;

	for( index = 0; index < unit->PacketCount; index++ )
	{
		packet = batch->PacketLengths[index];

		if ( packet == USB2_ISO_PACKET_ERROR )
		{
			batch->Missed++;

			continue;
		}

		if ( packet > unit->Format.PacketBytes )
		{
			batch->Error = IOERR_BADLENGTH;

			return;
		}

		raw += packet;

		packet = Audio_CapturePacket( unit, (U8 *) ioreq->io_Data + index * unit->PacketBytes, packet, framesize );

		batch->PacketLengths[index] = packet;

		if ( packet == USB2_ISO_PACKET_ERROR )
		{
			batch->Missed++;
		}
		else
		{
			batch->Bytes += packet;
		}
	}

	if ( raw != ioreq->io_Actual )
	{
		batch->Error = IOERR_BADLENGTH;
	}
	else if ( ( unit->ImplicitRunning ) && ( ! batch->Missed ) && ( batch->Bytes ) )
	{
		Audio_ImplicitPublish( unit, batch->Bytes );
	}
}

// --

SEC_CODE void
Audio_Read_Done( struct AudioUnit *unit )
{
	struct USB2_IORequest *ioreq;

	U32 slot;
	U32 index;

	while(( ioreq = (PTR) GetMsg( unit->Stream->MsgPort ) ))
	{
		slot = ioreq->io_UserValue;

		if ( ( slot >= unit->ReadSlots ) || ( ioreq != unit->Stream->IORequests[slot] ) ||
			( ! unit->Reads[slot].Pending ) )
		{
			continue;
		}

		Audio_Read_Complete( unit, ioreq, & unit->Reads[slot] );
	}

	Audio_Read_Buffered( unit );

	Audio_Read_Start( unit );

	if ( ( ! unit->ReadActive ) && ( unit->ReadCount == unit->ReadSlots ) )
	{
		for( index = 0; index < unit->ReadSlots; index++ )
		{
			if ( unit->Reads[index].Pending )
			{
				return;
			}
		}

		unit->ReadStarved = TRUE;

		Audio_Feedback_Stop( unit );
	}
}

// --
