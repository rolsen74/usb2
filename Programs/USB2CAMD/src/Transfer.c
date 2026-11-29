
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Bridge.h"

// --

static void
ReceivePackets( struct CamdPipe *pipe, const U8 *buffer, U32 size )
{
	U32 offset;
	U8 cable;
	U8 length;

	for( offset = 0; offset < size; offset += MIDI_PACKET )
	{
		cable = buffer[offset] >> 4;

		length = Camd_PacketLength( buffer[offset] );

		if ( ( cable < pipe->CableCount ) && ( length ) )
		{
			Camd_Receive( & pipe->Cables[cable], buffer + offset + 1, length );
		}
	}
}

// --

static U32
SendPackets( struct CamdPipe *pipe, U8 *buffer )
{
	MidiMsg message;
	U32 size;
	U32 length;
	U8 error;
	U32 messages;

	size = 0;
	messages = 0;

	error = ICamd->GetMidiErr( pipe->Node );

	if ( error )
	{
		FPrintf( ErrorOutput(), "USB2CAMD CAMD queue error ($%02lx).\n", (U32) error );
	}

	while( pipe->EP->EndPointMax - size >= MIDI_PACKET )
	{
		if ( pipe->SysExOffset < pipe->SysExSize )
		{
			length = Camd_EncodeSysEx( buffer + size, pipe->SysExCable, pipe->SysEx + pipe->SysExOffset,
				pipe->SysExSize - pipe->SysExOffset );

			pipe->SysExOffset += length;
			size += MIDI_PACKET;

			continue;
		}

		// Bound the amount of queue processing per endpoint and wake again if needed.
		if ( messages == 1024 )
		{
			Signal( FindTask( NULL ), 1UL << pipe->Node->mi_ReceiveSigBit );

			break;
		}

		if ( ! ICamd->GetMidi( pipe->Node, & message ) )
		{
			break;
		}

		messages++;

		if ( message.mm_Status == 0xf0 )
		{
			length = ICamd->QuerySysEx( pipe->Node );

			if ( ( message.mm_Port >= pipe->CableCount ) || ( length < 2 ) || ( length > CAMD_SYSEX_MAX ) )
			{
				ICamd->SkipSysEx( pipe->Node );

				continue;
			}

			if ( ( ICamd->GetSysEx( pipe->Node, pipe->SysEx, length ) == length ) &&
				( pipe->SysEx[0] == 0xf0 ) && ( pipe->SysEx[length - 1] == 0xf7 ) )
			{
				pipe->SysExCable = message.mm_Port;
				pipe->SysExOffset = 0;
				pipe->SysExSize = length;
			}
		}
		else if ( ( message.mm_Port < pipe->CableCount ) &&
			( Camd_EncodeMessage( buffer + size, message.mm_Port, message.mm_Data ) ) )
		{
			size += MIDI_PACKET;
		}
	}

	return ( size );
}

// --

static BOOL
PumpPipe( struct CamdPipe *pipe )
{
	struct USB2_IORequest *io;

	BOOL input;
	S32 error;

	input = ( pipe->Address & EPADR_Dir_In ) != 0;
	io = pipe->EP->IORequests[0];

	if ( pipe->Pending )
	{
		if ( ! CheckIO( (PTR) io ) )
		{
			return ( TRUE );
		}

		error = WaitIO( (PTR) io );

		pipe->Pending = FALSE;

		if ( ( error ) || ( io->io_Actual > io->io_Length ) ||
			( io->io_Actual % MIDI_PACKET ) || ( ( ! input ) && ( io->io_Actual != io->io_Length ) ) )
		{
			return ( FALSE );
		}

		if ( input )
		{
			ReceivePackets( pipe, io->io_Data, io->io_Actual );
		}
	}

	if ( ! input )
	{
		io->io_Length = SendPackets( pipe, io->io_Data );

		if ( ! io->io_Length )
		{
			return ( TRUE );
		}
	}

	SendIO( (PTR) io );

	pipe->Pending = TRUE;

	return ( TRUE );
}

// --

BOOL
Camd_Pump( struct CamdSession *session )
{
	struct USB2_NotifyMessage *message;
	struct CamdPipe *pipe;

	BOOL detached;

	detached = FALSE;

	while( ( message = (PTR) GetMsg( session->Reg->Stack_MsgPort ) ) )
	{
		detached |= ( message->nm_Command == USBNC_Detached );

		ReplyMsg( (PTR) message );
	}

	if ( detached )
	{
		return ( FALSE );
	}

	for( pipe = session->Pipes; pipe; pipe = pipe->Next )
	{
		if ( ! PumpPipe( pipe ) )
		{
			FPrintf( ErrorOutput(), "USB2CAMD transfer failed on %s endpoint %02lx.\n",
				session->Name, (U32) pipe->Address );

			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --
