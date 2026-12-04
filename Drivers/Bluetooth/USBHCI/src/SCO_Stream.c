
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

struct SCOStreamSlot
{
	struct USB2_IORequest *In;
	struct USB2_IORequest *Out;

	U16 InLengths[BT_SCO_MAX_INTERVALS];
	U16 OutLengths[BT_SCO_MAX_INTERVALS];
	U32 Count;
	U32 Expected;
};

// --

U32
BTUSB_SCOBatchSize( struct BTUSB *usb, U32 alignment )
{
	struct USB2_ISOContinuation limits;

	U32 count;

	if ( ( usb->USB2->USB2_Attr_Get( usb->Registration->FKT_ID, USB2Tag_Attr_ISOContinuation,
		&limits, sizeof( limits ) ) != sizeof( limits ) ) ||
		( limits.MaxInCapacity < usb->SCOIn->EndPointMax ) || ( limits.MaxOutCapacity < usb->SCOOut->EndPointMax ) )
	{
		return ( 0 );
	}

	count = MIN( BT_SCO_MAX_INTERVALS, limits.MaxPairUsecs / 2000U );

	if ( limits.MaxBatchPackets )
	{
		count = MIN( count, limits.MaxBatchPackets );
	}

	count -= count % alignment;

	return ( count * 1000U < limits.MinBatchUsecs ? 0 : count );
}

// --

static S32
Submit( struct BTUSB *usb, const struct BTSCOStream *stream, struct SCOStreamSlot *slot,
	U32 index, U32 count, U8 flags )
{
	U32 stride;
	U32 packet;
	S32 error;

	slot->Count = count;
	slot->Expected = 0;

	if ( stream->Produce )
	{
		stride = usb->SCOOut->EndPointMax;

		error = stream->Produce( stream->Context, usb->SCOOut->Buffers[index], slot->OutLengths, count, stride );

		if ( error )
		{
			return ( error );
		}

		for ( packet = 0; packet < count; packet++ )
		{
			if ( ( ! slot->OutLengths[packet] ) || ( slot->OutLengths[packet] > stride ) )
			{
				return ( IOERR_BADLENGTH );
			}

			slot->Expected += slot->OutLengths[packet];
		}

		slot->Out = BTUSB_PrepareSCO( usb->SCOOut, index, CMD_WRITE, slot->OutLengths, count, flags );
	}

	if ( stream->Consume )
	{
		for ( packet = 0; packet < count; packet++ )
		{
			slot->InLengths[packet] = BT_SCO_LOST_INTERVAL;
		}

		slot->In = BTUSB_PrepareSCO( usb->SCOIn, index, CMD_READ, slot->InLengths, count, flags );

		SendIO( (PTR) slot->In );
	}

	if ( slot->Out )
	{
		SendIO( (PTR) slot->Out );
	}

	return ( 0 );
}

// --

static S32
Complete( struct BTUSB *usb, const struct BTSCOStream *stream, struct SCOStreamSlot *slot )
{
	struct USB2_IORequest *io;

	U32 packet;
	U32 stride;
	S32 error;
	S32 inError;

	error = 0;
	io = slot->Out;

	if ( io )
	{
		error = BTUSB_Wait( usb, io );

		if ( ( ! error ) && ( io->io_Actual != slot->Expected ) )
		{
			error = USB2Err_Host_RuntPacket;
		}

		io->io_IsoPacketLengths = NULL;
		io->io_IsoPacketCount = 0;
		slot->Out = NULL;
	}

	io = slot->In;

	if ( io )
	{
		inError = BTUSB_Wait( usb, io );

		io->io_IsoPacketLengths = NULL;
		io->io_IsoPacketCount = 0;
		slot->In = NULL;

		if ( ! error )
		{
			error = inError;
		}

		if ( ! error )
		{
			stride = usb->SCOIn->EndPointMax;

			for ( packet = 0; packet < slot->Count; packet++ )
			{
				if ( slot->InLengths[packet] > stride )
				{
					slot->InLengths[packet] = BT_SCO_LOST_INTERVAL;
				}
			}

			error = stream->Consume( stream->Context, io->io_Data, slot->InLengths, slot->Count, stride );
		}
	}

	return ( error );
}

// --

static void
StopRequest( struct USB2_IORequest *io )
{
	if ( io )
	{
		if ( ! CheckIO( (PTR) io ) )
		{
			AbortIO( (PTR) io );
		}

		WaitIO( (PTR) io );

		io->io_IsoPacketLengths = NULL;
		io->io_IsoPacketCount = 0;
	}
}

// --

S32
BTUSB_StreamSCO( PTR context, const struct BTSCOStream *stream )
{
	struct SCOStreamSlot slots[BTUSB_SCO_QUEUE_DEPTH];
	struct SCOStreamSlot *slot;
	struct BTUSB *usb;

	U32 limit;
	U32 alignment;
	U32 remaining;
	U32 queued;
	U32 completed;
	U32 index;
	U32 count;
	S32 error;

	if ( ( ! stream ) || ( ! stream->Intervals ) || ( ( ! stream->Produce ) && ( ! stream->Consume ) ) )
	{
		return ( IOERR_BADLENGTH );
	}

	usb = context;
	alignment = stream->BatchAlignment ? stream->BatchAlignment : 1;

	if ( stream->Intervals % alignment )
	{
		return ( IOERR_BADLENGTH );
	}

	limit = BTUSB_SCOBatchSize( usb, alignment );

	if ( ! limit )
	{
		return ( IOERR_NOCMD );
	}

	remaining = stream->Intervals;
	queued = 0;
	completed = 0;

	for ( index = 0; index < BTUSB_SCO_QUEUE_DEPTH; index++ )
	{
		slots[index].In = NULL;
		slots[index].Out = NULL;
	}

	error = BTUSB_StopError( usb );

	while ( ( ! error ) && ( ( remaining ) || ( completed != queued ) ) )
	{
		if ( ( remaining ) && ( queued - completed < BTUSB_SCO_QUEUE_DEPTH ) )
		{
			index = queued % BTUSB_SCO_QUEUE_DEPTH;
			count = MIN( remaining, limit );

			error = Submit( usb, stream, &slots[index], index, count,
				queued ? USB2_ISO_CONTINUE : USB2_ISO_STREAM_START );

			remaining -= count;
			queued++;
		}
		else
		{
			slot = &slots[completed % BTUSB_SCO_QUEUE_DEPTH];

			error = Complete( usb, stream, slot );

			completed++;
		}
	}

	for ( index = 0; index < BTUSB_SCO_QUEUE_DEPTH; index++ )
	{
		StopRequest( slots[index].In );

		StopRequest( slots[index].Out );
	}

	return ( error );
}

// --
