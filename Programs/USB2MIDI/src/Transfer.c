
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"
#include <string.h>

// --

static BOOL
MIDI_Detached( struct USB2_Register *reg )
{
	struct USB2_NotifyMessage *message;

	BOOL detached;

	detached = FALSE;

	while( ( message = (PTR) GetMsg( reg->Stack_MsgPort ) ) )
	{
		detached |= ( message->nm_Command == USBNC_Detached );

		ReplyMsg( (PTR) message );
	}

	return ( detached );
}

// --

S32
MIDI_Transfer( struct USB2_Register *reg, struct USB2_EPResource *ep, const U8 *data, U32 size, U8 version )
{
	struct USB2_IORequest *io;

	U8 *buffer;
	U8 packet[16];
	U32 pending;
	U32 offset;
	U32 used;
	U32 length;
	U32 index;
	S32 error;
	BOOL detached;

	io = ep->IORequests[0];
	buffer = ep->Buffers[0];
	io->io_Data = buffer;

	if ( data )
	{
		io->io_Command = CMD_WRITE;
		io->io_TimeOut = 5000000U;

		for( offset = 0; offset < size; offset += length )
		{
			length = version == 2 ? MIDI_UMPSize( data[offset + 3] ) : size;

			if ( ( version == 2 ) && ( length > ep->EndPointMax ) )
			{
				FPrintf( ErrorOutput(), "Endpoint packet size is too small for this UMP.\n" );

				return ( RETURN_FAIL );
			}

			memcpy( buffer, data + offset, length );

			io->io_Length = length;

			error = DoIO( (PTR) io );

			if ( ( error ) || ( io->io_Actual != length ) )
			{
				FPrintf( ErrorOutput(), "USB MIDI write failed (%ld, %lu/%lu bytes).\n", error, io->io_Actual, length );

				return ( RETURN_FAIL );
			}
		}

		return ( RETURN_OK );
	}

	// One USB packet lets short MIDI events reach the application promptly.
	io->io_Command = CMD_READ;
	io->io_Length = ep->EndPointMax;
	io->io_TimeOut = 0;
	io->io_AllowShortPackets = TRUE;

	if ( ( io->io_Length < MIDI_PACKET ) || ( io->io_Length > MIDI_BUFFER ) )
	{
		FPrintf( ErrorOutput(), "Unsupported USB MIDI endpoint packet size.\n" );

		return ( RETURN_FAIL );
	}

	used = 0;
	length = 0;

	for( ;; )
	{
		SendIO( (PTR) io );

		do
		{
			pending = Wait( ep->MsgPortBit | reg->Stack_MsgPortBit | SIGBREAKF_CTRL_C );

			detached = MIDI_Detached( reg );

			if ( ( detached ) || ( pending & SIGBREAKF_CTRL_C ) )
			{
				if ( ! CheckIO( (PTR) io ) )
				{
					AbortIO( (PTR) io );
				}

				WaitIO( (PTR) io );

				if ( detached )
				{
					FPrintf( ErrorOutput(), "USB MIDI device disconnected.\n" );
				}

				return ( detached ? RETURN_FAIL : RETURN_OK );
			}
		}
		while( ! CheckIO( (PTR) io ) );

		error = WaitIO( (PTR) io );

		if ( ( error ) || ( io->io_Actual > io->io_Length ) || ( io->io_Actual % MIDI_PACKET ) )
		{
			FPrintf( ErrorOutput(), "USB MIDI read failed (%ld, %lu bytes).\n", error, io->io_Actual );

			return ( RETURN_FAIL );
		}

		for( offset = 0; offset < io->io_Actual; offset += MIDI_PACKET )
		{
			if ( version == 2 )
			{
				if ( ! used )
				{
					length = MIDI_UMPSize( buffer[offset + 3] );
				}

				memcpy( packet + used, buffer + offset, MIDI_PACKET );

				used += MIDI_PACKET;

				if ( used != length )
				{
					continue;
				}

				MIDI_SwapWords( packet, length );

				for( index = 0; index < length; index += MIDI_PACKET )
				{
					if ( Printf( "%s%02lx%02lx%02lx%02lx", index ? " " : "", (U32) packet[index],
						(U32) packet[index + 1], (U32) packet[index + 2], (U32) packet[index + 3] ) < 0 )
					{
						return ( RETURN_FAIL );
					}
				}

				if ( PutStr( "\n" ) < 0 )
				{
					return ( RETURN_FAIL );
				}

				used = 0;
			}
			else if ( ( buffer[offset] & 0x0f ) >= 2 )
			{
				if ( Printf( "%02lx %02lx %02lx %02lx\n", (U32) buffer[offset], (U32) buffer[offset + 1],
					(U32) buffer[offset + 2], (U32) buffer[offset + 3] ) < 0 )
				{
					return ( RETURN_FAIL );
				}
			}
		}
	}
}

// --
