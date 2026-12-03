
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
Audio_RawStart( struct AudioUnit *unit, struct IOStdReq *client )
{
	struct AudioUSBPackets packets;
	struct USB2_IORequest *ioreq;

	U8 *buffer;
	U32 index;
	U32 count;
	U32 stride;
	U16 length;
	S32 capture;

	if ( unit->Format.Encoding != AUDIO_ENCODING_USB_PACKETS )
	{
		client->io_Error = IOERR_NOCMD;

		return ( FALSE );
	}

	if ( ( ! unit->Stream ) || ( ! unit->RateValid ) || ( unit->RawActive ) )
	{
		client->io_Error = IOERR_UNITBUSY;

		return ( FALSE );
	}

	if ( ( ! client->io_Data ) || ( client->io_Length != sizeof( packets ) ) )
	{
		client->io_Error = IOERR_BADLENGTH;

		return ( FALSE );
	}

	CopyMem( client->io_Data, &packets, sizeof( packets ) );

	count = packets.Count;
	stride = unit->PacketBytes;

	if ( ( ! packets.Data ) || ( ! packets.Lengths ) || ( ! count ) || ( count > unit->PacketCount ) ||
		( packets.Capacity < count * stride ) )
	{
		client->io_Error = IOERR_BADLENGTH;

		return ( FALSE );
	}

	if ( ! Audio_Read_Prepare( unit ) )
	{
		client->io_Error = AUDIO_ERR_CLOCK_LOST;

		return ( FALSE );
	}

	capture = !! ( unit->EndPoint & EPADR_Dir_Mask );
	buffer = unit->Stream->Buffers[0];

	for( index = 0; index < count; index++ )
	{
		length = USB2_ISO_PACKET_ERROR;

		if ( ! capture )
		{
			length = packets.Lengths[index];

			if ( ( ( ! length ) && ( unit->Controller != HCDTYPE_XHCI ) ) || ( length > unit->Format.PacketBytes ) )
			{
				client->io_Error = IOERR_BADLENGTH;

				return ( FALSE );
			}

			CopyMem( (U8 *) packets.Data + stride * index, buffer + stride * index, length );
		}

		unit->RawLengths[index] = length;
	}

	if ( client->io_Flags & AUDIO_IO_ABORT )
	{
		client->io_Error = IOERR_ABORTED;

		return ( FALSE );
	}

	unit->IOStarted = TRUE;
	unit->RawPackets = packets;
	unit->RawActive = client;
	ioreq = unit->Stream->IORequests[0];
	ioreq->io_Command = capture ? CMD_READ : CMD_WRITE;
	ioreq->io_Data = buffer;
	ioreq->io_Length = count * stride;
	ioreq->io_Actual = 0;
	ioreq->io_Offset = 0;
	ioreq->io_TimeOut = AUDIO_READ_TIMEOUT;
	ioreq->io_AllowShortPackets = capture;
	ioreq->io_IsoPacketLengths = unit->RawLengths;
	ioreq->io_IsoPacketCount = count;

	Audio_Feedback_Start( unit );

	SendIO( (PTR) ioreq );

	return ( TRUE );
}

// --
