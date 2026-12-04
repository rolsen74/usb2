
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"
#include "../../../inc_Private/usb2_smartcard_atr.h"

// --

static LONG
PrepareVoltage( struct SmartCardReader *reader, struct SmartCardCommand *command )
{
	struct SmartCardCommand power;
	struct TimeRequest *timer;

	static const struct SmartCardCommand empty;
	LONG result;

	IExec->CopyMem( &empty, &power, sizeof( power ) );

	power.Slot = command->Slot;
	power.StartUS = command->StartUS;
	power.BudgetUS = command->BudgetUS;
	power.Operation = USB2SCC_PowerOff;
	power.InputSize = 0;
	power.Voltage = 0;
	power.Reply.Length = 0;
	power.Reply.State = USB2SC_Unknown;
	power.Reply.ReaderError = 0;

	result = SmartCard_Exchange( reader, &power );

	if ( result )
	{
		command->Reply = power.Reply;

		return ( result );
	}

	reader->CommandSent = FALSE;

	if ( power.Reply.State != USB2SC_Inactive )
	{
		return ( USB2SC_ReaderError );
	}

	// CCID 6.1.1 requires at least 10 ms without power before changing voltage.
	timer = reader->ClockRequest;
	timer->Request.io_Command = TR_ADDREQUEST;
	timer->Time.Seconds = 0;
	timer->Time.Microseconds = 10000;

	return ( IExec->DoIO( &timer->Request ) ? USB2SC_USBError : USB2SC_Okay );
}

// --

LONG
SmartCard_Exchange( struct SmartCardReader *reader, struct SmartCardCommand *command )
{
	struct USB2SmartCardReply *reply;
	struct USB2_EPResource *endpoint;

	static const U8 opcodes[] = {
		[USB2SCC_Status] = 0x65,
		[USB2SCC_PowerOn] = 0x62,
		[USB2SCC_PowerOff] = 0x63,
		[USB2SCC_Exchange] = 0x6f,
		[USB2SCC_ExchangeTPDU] = 0x6f,
		[USB2SCC_ExchangeCharacter] = 0x6f,
		[USB2SCC_SetParameters] = 0x61,
		[USB2SCC_ResetParameters] = 0x6d,
		[USB2SCC_SetRateClock] = 0x73,
		[USB2SCC_Escape] = 0x6b,
		[USB2SCC_Clock] = 0x6e,
		[USB2SCC_T0Classes] = 0x6a,
		[USB2SCC_Mechanical] = 0x71,
		[USB2SCC_ClockStatus] = 0x65,
		[CCID_OP_PARAMETERS] = 0x6c
	};
	U8 *buffer;
	U32 size;
	U32 actual;
	U32 length;
	U32 start;
	S32 usbError;
	LONG result;
	U8 expected;
	U8 sequence;
	U8 slot;
	BOOL abortable;
	BOOL parameters_op;
	BOOL raw;
	U32 exchange;
	U32 clock;
	U32 rate;

	size = command->InputSize;
	slot = command->Slot;
	reply = &command->Reply;
	exchange = reader->Info.Features & 0x00070000U;
	raw = ( command->Operation == USB2SCC_ExchangeTPDU ) || ( command->Operation == USB2SCC_ExchangeCharacter );
	parameters_op = ( command->Operation == CCID_OP_PARAMETERS ) ||
		( command->Operation == USB2SCC_SetParameters ) || ( command->Operation == USB2SCC_ResetParameters );

	if ( ( ( command->Operation == USB2SCC_ExchangeTPDU ) && ( exchange != 0x10000U ) ) ||
		( ( command->Operation == USB2SCC_ExchangeCharacter ) && ( exchange ) ) ||
		( ( command->Operation == USB2SCC_SetParameters ) &&
		  ( ( reader->Info.Features & 0x40U ) || ( ! ( reader->Protocols & ( 1U << command->Protocol ) ) ) ) ) )
	{
		return ( USB2SC_Unsupported );
	}

	if ( ( ( command->T1 ) && ( ! ( reader->Protocols & 2 ) || ( reader->TimingType[slot] == 1 ) ) ) ||
		( ( command->Operation == USB2SCC_Clock ) && ( ! ( reader->Info.Features & 0x100 ) ) ) ||
		( ( command->Operation == USB2SCC_T0Classes ) &&
		  ( ( exchange < USB2SMARTCARD_SHORT_APDU ) || ( ! ( reader->Protocols & 1 ) ) ) ) ||
		( ( command->Operation == USB2SCC_Mechanical ) &&
		  ( ! ( reader->Descriptor.Mechanical & 0x08U ) ) ) )
	{
		return ( USB2SC_Unsupported );
	}

	if ( command->Operation == USB2SCC_SetRateClock )
	{
		clock = CCID_Read32( command->Input );
		rate = CCID_Read32( command->Input + 4 );

		// In auto mode the reader returns its active settings and ignores the inputs.
		if ( ( ! clock ) && ( reader->Info.Features & 0x10 ) )
		{
			clock = reader->Capabilities.DefaultClockKHz;

			CCID_Write32( command->Input, clock );
		}

		if ( ( ! rate ) && ( reader->Info.Features & 0x20 ) )
		{
			rate = reader->Capabilities.DefaultRateBps;

			CCID_Write32( command->Input + 4, rate );
		}

		if ( ( ( ! ( reader->Info.Features & 0x10 ) ) &&
			( ( clock < reader->Capabilities.DefaultClockKHz ) || ( clock > reader->Capabilities.MaximumClockKHz ) || ( ! clock ) ||
			  ( ( ! reader->Capabilities.ClockCount ) && ( clock != reader->Capabilities.DefaultClockKHz ) &&
			    ( clock != reader->Capabilities.MaximumClockKHz ) ) ) ) ||
			( ( ! ( reader->Info.Features & 0x20 ) ) &&
			( ( rate < reader->Capabilities.DefaultRateBps ) || ( rate > reader->Capabilities.MaximumRateBps ) || ( ! rate ) ) ) )
		{
			return ( USB2SC_BadArgument );
		}

		reader->ActiveClock[slot] = 0;
		reader->WaitUS[slot] = 0;
	}

	if ( ( size > reader->Info.MaxMessage - CCID_HEADER ) ||
		( ( command->Operation == USB2SCC_ExchangeCharacter ) &&
		  ( command->OutputLimit > reader->Info.MaxMessage - CCID_HEADER ) ) )
	{
		return ( USB2SC_BadArgument );
	}

	if ( command->Operation == USB2SCC_PowerOn )
	{
		if ( command->Voltage ? ! ( reader->Voltages & ( 1U << ( command->Voltage - 1 ) ) ) :
			! ( reader->Info.Features & 0x0000000cUL ) )
		{
			return ( USB2SC_Unsupported );
		}

		if ( command->Voltage )
		{
			// Readers with automatic activation require auto selection on their first PowerOn.
			if ( ( reader->Info.Features & 4U ) && ( ! reader->Activated[slot] ) )
			{
				return ( USB2SC_Unsupported );
			}

			result = PrepareVoltage( reader, command );

			if ( result )
			{
				return ( result );
			}
		}

		SmartCard_ClearTiming( reader, slot );
	}

	if ( command->Operation == USB2SCC_PowerOff )
	{
		SmartCard_ClearTiming( reader, slot );
	}

	if ( ( command->Operation == USB2SCC_SetParameters ) || ( command->Operation == USB2SCC_ResetParameters ) )
	{
		reader->WaitUS[slot] = 0;
		reader->TimingType[slot] = 0;

		if ( reader->Info.Features & 0x10 )
		{
			reader->ActiveClock[slot] = 0;
		}
	}

	if ( ( command->Operation == USB2SCC_Exchange ) &&
		( ! ( reader->Info.Features & ( USB2SMARTCARD_SHORT_APDU | USB2SMARTCARD_EXTENDED_APDU ) ) ) )
	{
		return ( USB2SC_Unsupported );
	}

	buffer = reader->Buffer;
	sequence = reader->Sequence++;
	abortable = ( command->Operation == USB2SCC_PowerOn ) || ( command->Operation == USB2SCC_Exchange ) || ( raw );
	expected = abortable ? 0x80 : 0x81;

	if ( command->Operation == USB2SCC_Mechanical )
	{
		abortable = TRUE;
	}

	if ( command->Operation == USB2SCC_Escape )
	{
		expected = 0x83;
		abortable = TRUE;

		SmartCard_ClearTiming( reader, slot );
	}
	else if ( command->Operation == USB2SCC_SetRateClock )
	{
		expected = 0x84;
	}

	if ( parameters_op )
	{
		expected = 0x82;
	}

	buffer[0] = opcodes[command->Operation];
	buffer[1] = (U8) size;
	buffer[2] = (U8) ( size >> 8 );
	buffer[3] = 0;
	buffer[4] = 0;
	buffer[5] = slot;
	buffer[6] = sequence;
	buffer[7] = command->Voltage;
	buffer[8] = 0;
	buffer[9] = 0;

	if ( command->T1 )
	{
		buffer[7] = command->BWI;

		if ( command->BWI )
		{
			reader->FirstWaitUS = MIN( (uint64_t) ( reader->WaitUS[slot] ? reader->WaitUS[slot] : CCID_UNKNOWN_WAIT_US ) *
				command->BWI, CCID_COMMAND_US );
		}
	}

	if ( command->Operation == USB2SCC_ExchangeCharacter )
	{
		buffer[8] = command->OutputLimit;
		buffer[9] = command->OutputLimit >> 8;
	}
	else if ( command->Operation == USB2SCC_SetParameters )
	{
		buffer[7] = command->Protocol;
	}

	else if ( ( command->Operation == USB2SCC_Clock ) || ( command->Operation == USB2SCC_T0Classes ) ||
		( command->Operation == USB2SCC_Mechanical ) )
	{
		buffer[7] = command->Control[0];
		buffer[8] = command->Control[1];
		buffer[9] = command->Control[2];
	}

	if ( size )
	{
		IExec->CopyMem( command->Input, buffer + CCID_HEADER, size );
	}

	start = command->StartUS;
	endpoint = reader->Out;

	usbError = SmartCard_Transfer( reader, endpoint, CMD_WRITE, buffer, CCID_HEADER + size,
		start, command->BudgetUS, CCID_IO_US, &actual );

	if ( usbError == USB2Err_Device_Detached )
	{
		return ( USB2SC_NoReader );
	}

	if ( ( usbError ) || ( actual != CCID_HEADER + size ) )
	{
		if ( usbError == USB2Err_Stack_NoMemory )
		{
			return ( USB2SC_NoMemory );
		}

		if ( ( usbError == USB2Err_Host_Stall ) && ( ! actual ) )
		{
			// The endpoint rejected the command before accepting any data.
			if ( reader->USB->USB2_EPRes_Destall( endpoint ) )
			{
				return ( USB2SC_USBError );
			}

			reader->Faulted = TRUE;

			IExec->DebugPrintF( "USB2 CCID: bulk OUT remains halted, reconnect reader\n" );

			return ( USB2SC_USBError );
		}

		result = USB2SC_USBError;

		goto recover;
	}

	endpoint = reader->In;

	result = SmartCard_Receive( reader, slot, sequence, expected, reader->ReceiveSize,
		start, command->BudgetUS, CCID_RECEIVE_NORMAL, &length, &usbError );

	if ( ( result == USB2SC_NoReader ) || ( result == USB2SC_USBError ) || ( result == USB2SC_ProtocolError ) )
	{
		goto recover;
	}

	reply->State = buffer[7] & 0x03;

	if ( reply->State != USB2SC_Active )
	{
		SmartCard_ClearTiming( reader, slot );
	}

	if ( reply->State == USB2SC_NoCard )
	{
		reader->SlotSession[slot] = 0;
		reader->Activated[slot] = FALSE;
	}

	reply->ReaderError = ( result == USB2SC_ReaderError ) ? buffer[8] : 0;

	if ( result == USB2SC_ReaderError )
	{
		return ( result );
	}

	if ( expected == 0x84 )
	{
		struct USB2SmartCardRateClock timing;

		if ( ( length != 8 ) || ( buffer[9] ) || ( reply->State != USB2SC_Active ) )
		{
			return ( USB2SC_ProtocolError );
		}

		timing.ClockKHz = CCID_Read32( buffer + CCID_HEADER );
		timing.RateBps = CCID_Read32( buffer + CCID_HEADER + 4 );

		if ( ( ! timing.ClockKHz ) || ( ! timing.RateBps ) )
		{
			return ( USB2SC_ProtocolError );
		}

		reader->ActiveClock[slot] = timing.ClockKHz;

		if ( reader->TimingType[slot] )
		{
			reader->WaitUS[slot] = SmartCard_WaitTime( reader, slot, reader->TimingType[slot] - 1, reader->TimingParameters[slot] );
		}

		IExec->CopyMem( &timing, command->Output, sizeof( timing ) );

		reply->Length = sizeof( timing );

		return ( USB2SC_Okay );
	}

	if ( expected == 0x83 )
	{
		if ( ( buffer[9] ) || ( length > command->OutputLimit ) )
		{
			return ( USB2SC_ProtocolError );
		}
	}

	if ( ( expected == 0x81 ) && ( ( buffer[9] > 3 ) || ( length ) ) )
	{
		return ( USB2SC_ProtocolError );
	}

	if ( ( command->Operation == USB2SCC_Clock ) || ( command->Operation == USB2SCC_ClockStatus ) )
	{
		command->Output[0] = buffer[9];
		reply->Length = 1;

		return ( USB2SC_Okay );
	}

	if ( parameters_op )
	{
		struct USB2SmartCardParameters parameters;

		if ( buffer[9] > 1 )
		{
			return ( USB2SC_Unsupported );
		}

		if ( ( reply->State == USB2SC_NoCard ) || ( length != ( buffer[9] ? 7U : 5U ) ) )
		{
			return ( USB2SC_ProtocolError );
		}

		parameters = (struct USB2SmartCardParameters) { 0 };
		parameters.Protocol = buffer[9];
		parameters.Length = length;

		if ( reply->State == USB2SC_Active )
		{
			reader->TimingType[slot] = buffer[9] + 1;

			IExec->CopyMem( buffer + CCID_HEADER, reader->TimingParameters[slot], length );

			reader->WaitUS[slot] = SmartCard_WaitTime( reader, slot, buffer[9], buffer + CCID_HEADER );
		}

		IExec->CopyMem( buffer + CCID_HEADER, parameters.Data, length );

		IExec->CopyMem( &parameters, command->Output, sizeof( parameters ) );

		reply->Length = sizeof( parameters );

		return ( USB2SC_Okay );
	}

	if ( ( expected == 0x80 ) && ( buffer[9] ) )
	{
		result = USB2SC_Unsupported;

		goto recover;
	}

	if ( ( ( expected == 0x81 ) && ( length ) ) || ( ( raw ) && ( length > command->OutputLimit ) ) ||
		( ( command->Operation == USB2SCC_PowerOn ) && ( ( reply->State != USB2SC_Active ) ||
		  ( length > USB2SMARTCARD_ATR_MAX ) || ( ! USB2_SmartCardValidATR( buffer + CCID_HEADER, length ) ) ) ) ||
		( ( command->Operation == USB2SCC_Exchange ) && ( ( reply->State != USB2SC_Active ) || ( length < 2 ) || ( length > command->OutputLimit ) ) ) )
	{
		// The final reply consumed the command even when its payload is invalid.
		return ( USB2SC_ProtocolError );
	}

	if ( command->Operation == USB2SCC_PowerOn )
	{
		reader->Activated[slot] = TRUE;
	}

	reply->Length = length;

	if ( length )
	{
		IExec->CopyMem( buffer + CCID_HEADER, command->Output, length );
	}

	return ( USB2SC_Okay );

recover:
	if ( ! reader->CommandSent )
	{
		return ( usbError == IOERR_ABORTED ? USB2SC_Cancelled : result );
	}

	if ( result != USB2SC_NoReader )
	{
		IExec->DebugPrintF( "USB2 CCID: slot %lu sequence %lu command $%02lx, result %ld USB %ld\n",
			(U32)slot, (U32)sequence, (U32)opcodes[command->Operation], result, usbError );

		if ( ( ! SmartCard_Recover( reader, endpoint, usbError, slot, sequence, expected, reader->ReceiveSize, abortable ) ) &&
			( ! reader->Stopped ) )
		{
			reader->Faulted = TRUE;

			IExec->DebugPrintF( "USB2 CCID: recovery failed for slot %lu, reconnect reader\n", (U32)slot );
		}
	}

	if ( ( reader->Active ) && ( reader->Active->Cancelled ) && ( ! reader->Stopped ) )
	{
		return ( USB2SC_Cancelled );
	}

	return ( reader->Stopped ? USB2SC_NoReader : result );
}

// --
