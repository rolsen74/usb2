
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"

// --

#define CCID_XFR_BLOCK 0x6f
#define CCID_DATA_BLOCK 0x80
#define CCID_CHAIN_COMPLETE 0
#define CCID_CHAIN_START 1
#define CCID_CHAIN_END 2
#define CCID_CHAIN_CONTINUE 3
#define CCID_CHAIN_NEXT 0x10

// --

LONG
SmartCard_ExtendedExchange( struct SmartCardReader *reader, struct SmartCardCommand *command )
{
	struct USB2_EPResource *endpoint;
	struct USB2SmartCardReply *reply;

	U8 *buffer;
	const U8 *input;
	U8 *output;
	U32 capacity;
	U32 limit;
	U32 actual;
	U32 length;
	U32 sent;
	U32 received;
	U32 part;
	U32 start;
	U32 budget;
	S32 usbError;
	LONG result;
	U8 slot;
	U8 sequence;
	U8 level;
	U8 chain;
	BOOL more;
	BOOL chainOpen;
	BOOL final;
	BOOL secure;
	BOOL extended;

	secure = command->Operation == USB2SCC_Secure;
	extended = ( reader->Info.Features & USB2SMARTCARD_EXTENDED_APDU ) != 0;

	if ( ( ! extended ) && ( ( ! secure ) || ( ! ( reader->Info.Features & USB2SMARTCARD_SHORT_APDU ) ) ) )
	{
		return ( USB2SC_Unsupported );
	}

	buffer = reader->Buffer;
	input = command->Operation == USB2SCC_Exchange ? command->Input : (PTR)( command + 1 );
	output = command->Operation == USB2SCC_Exchange ? command->Output : (PTR)( command + 1 );
	reply = &command->Reply;
	slot = command->Slot;
	capacity = reader->Info.MaxMessage + 1;
	limit = reader->Info.MaxMessage - CCID_HEADER;
	sent = 0;
	received = 0;
	chainOpen = FALSE;
	budget = command->BudgetUS;

	if ( secure )
	{
		if ( ( ! ( reader->PINSupport & ( 1U << input[0] ) ) ) ||
			( ( ! extended ) && ( command->InputSize > limit ) ) )
		{
			return ( USB2SC_Unsupported );
		}

		if ( input[1] )
		{
			budget = MIN( budget, ( input[1] + 2U ) * 1000000U );
		}
	}

	start = command->StartUS;

	for ( ;; )
	{
		part = MIN( command->InputSize - sent, limit );
		more = part < command->InputSize - sent;

		if ( ! part )
		{
			level = CCID_CHAIN_NEXT;
		}
		else if ( more )
		{
			level = sent ? CCID_CHAIN_CONTINUE : CCID_CHAIN_START;
		}
		else
		{
			level = sent ? CCID_CHAIN_END : CCID_CHAIN_COMPLETE;
		}

		sequence = reader->Sequence++;
		buffer[0] = secure ? 0x69 : CCID_XFR_BLOCK;
		buffer[1] = (U8) part;
		buffer[2] = (U8) ( part >> 8 );
		buffer[3] = (U8) ( part >> 16 );
		buffer[4] = 0;
		buffer[5] = slot;
		buffer[6] = sequence;
		buffer[7] = 0;
		buffer[8] = level;
		buffer[9] = 0;

		if ( part )
		{
			IExec->CopyMem( input + sent, buffer + CCID_HEADER, part );
		}

		endpoint = reader->Out;

		usbError = SmartCard_Transfer( reader, endpoint, CMD_WRITE, buffer, CCID_HEADER + part,
			start, budget, CCID_IO_US, &actual );

		if ( usbError == USB2Err_Device_Detached )
		{
			return ( USB2SC_NoReader );
		}

		if ( ( usbError ) || ( actual != CCID_HEADER + part ) )
		{
			if ( ( ! chainOpen ) && ( ! actual ) && ( usbError == USB2Err_Stack_NoMemory ) )
			{
				return ( USB2SC_NoMemory );
			}

			result = USB2SC_USBError;

			goto recover;
		}

		sent += part;
		endpoint = reader->In;

		result = SmartCard_Receive( reader, slot, sequence, CCID_DATA_BLOCK, capacity,
			start, budget, secure ? CCID_RECEIVE_SECURE : CCID_RECEIVE_EXTENDED, &length, &usbError );

		if ( result == USB2SC_NoReader )
		{
			return ( result );
		}

		if ( ( result != USB2SC_Okay ) && ( result != USB2SC_ReaderError ) )
		{
			goto recover;
		}

		reply->State = buffer[7] & 3;

		if ( reply->State != USB2SC_Active )
		{
			SmartCard_ClearTiming( reader, slot );
		}

		if ( reply->State == USB2SC_NoCard )
		{
			reader->SlotSession[slot] = 0;
			reader->Activated[slot] = FALSE;
		}

		reply->ReaderError = result == USB2SC_ReaderError ? buffer[8] : 0;

		if ( result == USB2SC_ReaderError )
		{
			if ( ( chainOpen ) && ( reply->ReaderError != 0xff ) )
			{
				goto recover;
			}

			return ( result );
		}

		result = USB2SC_ProtocolError;
		chain = buffer[9];

		if ( ( ! extended ) && ( chain ) )
		{
			goto recover;
		}

		if ( more )
		{
			if ( ( reply->State != USB2SC_Active ) || ( chain != CCID_CHAIN_NEXT ) || ( length ) )
			{
				goto recover;
			}

			chainOpen = TRUE;

			continue;
		}

		if ( level == CCID_CHAIN_NEXT )
		{
			if ( ( chain != CCID_CHAIN_CONTINUE ) && ( chain != CCID_CHAIN_END ) )
			{
				goto recover;
			}
		}
		else if ( ( chain != CCID_CHAIN_COMPLETE ) && ( chain != CCID_CHAIN_START ) )
		{
			goto recover;
		}

		final = ( chain == CCID_CHAIN_COMPLETE ) || ( chain == CCID_CHAIN_END );

		if ( ( reply->State != USB2SC_Active ) || ( ! length ) ||
			( length > command->OutputLimit - received ) )
		{
			// A terminal block already ended the exchange.
			if ( final )
			{
				return ( result );
			}

			goto recover;
		}

		IExec->CopyMem( buffer + CCID_HEADER, output + received, length );

		received += length;

		if ( final )
		{
			// The final block ends the transaction even if status words are missing.
			if ( received < 2 )
			{
				return ( USB2SC_ProtocolError );
			}

			reply->Length = received;

			return ( USB2SC_Okay );
		}

		if ( received == command->OutputLimit )
		{
			goto recover;
		}

		chainOpen = TRUE;
	}

recover:
	if ( ! reader->CommandSent )
	{
		return ( usbError == IOERR_ABORTED ? USB2SC_Cancelled : result );
	}

	IExec->DebugPrintF( "USB2 CCID: extended APDU failed for slot %lu sequence %lu, result %ld USB %ld\n",
		(U32) slot, (U32) sequence, result, usbError );

	if ( ( ! SmartCard_Recover( reader, endpoint, usbError, slot, sequence, CCID_DATA_BLOCK, capacity, TRUE ) ) &&
		( ! reader->Stopped ) )
	{
		reader->Faulted = TRUE;

		IExec->DebugPrintF( "USB2 CCID: recovery failed for slot %lu, reconnect reader\n", (U32) slot );
	}

	return ( reader->Stopped ? USB2SC_NoReader : ( command->Cancelled ? USB2SC_Cancelled : result ) );
}

// --
