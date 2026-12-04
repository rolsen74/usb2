
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"
#include <dos/dos.h>

// --

static LONG
GetReader( struct USB2SmartCardIFace *Self, ULONG unit, struct USB2SmartCardInfo *info, ULONG *instance )
{
	struct SmartCardDriver *base;
	struct SmartCardReader *reader;

	LONG result;

	if ( ( unit >= USB2SMARTCARD_UNITS ) || ( ! info ) )
	{
		return ( USB2SC_BadArgument );
	}

	base = (PTR) Self->Data.LibBase;

	IExec->ObtainSemaphore( & base->Lock );

	reader = base->Readers[unit];
	result = USB2SC_NoReader;

	if ( reader )
	{
		*info = reader->Info;

		if ( instance )
		{
			*instance = reader->Instance;
		}

		result = USB2SC_Okay;
	}

	IExec->ReleaseSemaphore( & base->Lock );

	return ( result );
}

// --

LONG
SmartCard_GetInfo( struct USB2SmartCardIFace *Self, ULONG unit, struct USB2SmartCardInfo *info )
{
	return ( GetReader( Self, unit, info, NULL ) );
}

// --

LONG
SmartCard_GetInstance( struct USB2SmartCardIFace *Self, ULONG unit, struct USB2SmartCardInfo *info, ULONG *instance )
{
	if ( ! instance )
	{
		return ( USB2SC_BadArgument );
	}

	*instance = 0;

	return ( GetReader( Self, unit, info, instance ) );
}

// --

static S32
IsShortAPDU( const U8 *data, ULONG size )
{
	ULONG length;

	if ( ( ! data ) || ( size < 4 ) || ( size > USB2SMARTCARD_APDU_MAX ) )
	{
		return ( FALSE );
	}

	if ( size <= 5 )
	{
		return ( TRUE );
	}

	length = data[4];

	return ( ( length ) && ( ( size == 5 + length ) || ( size == 6 + length ) ) );
}

// --

static S32
SecureTemplate( const U8 *data, ULONG size )
{
	U32 offset;

	if ( ( ! data ) || ( size < 19 ) || ( size > 20 + USB2SMARTCARD_APDU_MAX ) ||
		( data[0] > 1 ) || ( ( data[0] ) && ( size < 22 ) ) )
	{
		return ( FALSE );
	}

	if ( data[0] )
	{
		if ( ( data[11] > 3 ) && ( data[11] != 0xff ) )
		{
			return ( FALSE );
		}

		offset = 18 + ( data[11] != 0 ) + ( data[11] == 3 );
	}
	else
	{
		if ( ( data[8] > 1 ) && ( data[8] != 0xff ) )
		{
			return ( FALSE );
		}

		offset = 15;
	}

	return ( ( size >= offset + 4 ) && ( data[offset + 1] == ( data[0] ? 0x24 : 0x20 ) ) &&
		( IsShortAPDU( data + offset, size - offset ) ) );
}

// --

static ULONG
ShortResponseLimit( const U8 *data, ULONG size )
{
	U8 le;

	if ( ( size == 5 ) || ( ( size > 5 ) && ( size == 6U + data[4] ) ) )
	{
		le = data[size - 1];

		return ( 2 + ( le ? le : 256U ) );
	}

	return ( 2 );
}

// --

static ULONG
ExtendedResponseLimit( const U8 *data, ULONG size )
{
	ULONG length;

	if ( ( ! data ) || ( size < 7 ) || ( size > USB2SMARTCARD_EXTENDED_COMMAND_MAX ) || ( data[4] ) )
	{
		return ( 0 );
	}

	length = ( (ULONG) data[5] << 8 ) | data[6];

	if ( size != 7 )
	{
		if ( ! length )
		{
			return ( 0 );
		}

		if ( size == 7 + length )
		{
			return ( 2 );
		}

		if ( size != 9 + length )
		{
			return ( 0 );
		}

		length = ( (ULONG) data[size - 2] << 8 ) | data[size - 1];
	}

	return ( ( length ? length : 65536U ) + 2 );
}

// --

static S32
ControlInput( U32 operation, const U8 *data, U32 size )
{
	switch ( operation )
	{
		case USB2SCC_SetRateClock:
			return ( ( data ) && ( size == sizeof( struct USB2SmartCardRateClock ) ) );

		case USB2SCC_Escape:
			return ( ( size <= USB2SMARTCARD_RAW_MAX ) && ( ( ! size ) || ( data ) ) );

		case USB2SCC_Clock:
			return ( ( data ) && ( size == 1 ) && ( data[0] <= 1 ) );

		case USB2SCC_T0Classes:
			return ( ( data ) && ( size == 3 ) && ( data[0] <= 3 ) );

		case USB2SCC_Mechanical:
			return ( ( data ) && ( size == 1 ) && ( ( data[0] == 4 ) || ( data[0] == 5 ) ) );

		case USB2SCC_ClockStatus:
			return ( ! size );

		default:
			return ( FALSE );
	}
}

// --

static LONG
Command( struct SmartCardDriver *base, ULONG unit, ULONG instance, ULONG slot,
	U32 operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply, BOOL checkInstance, ULONG session, ULONG timeoutMs )
{
	struct SmartCardReader *reader;
	struct SmartCardCommand *command;
	struct MsgPort *port;
	const struct USB2SmartCardParameters *parameters;

	ULONG required;
	ULONG extra;
	ULONG signals;
	U8 bwi;
	BOOL t1;
	BOOL control;
	BOOL voltage_input;
	BOOL raw;
	BOOL secure;
	BOOL set_parameters;
	LONG result;
	S32 queued;

	if ( ! reply )
	{
		return ( USB2SC_BadArgument );
	}

	reply->Length = 0;
	reply->State = USB2SC_Unknown;
	reply->ReaderError = 0;

	bwi = 0;
	t1 = ( operation == USB2SCC_ExchangeT1TPDU ) || ( operation == USB2SCC_ExchangeT1Character );
	control = ( operation >= USB2SCC_SetRateClock ) && ( operation <= USB2SCC_ClockStatus );

	if ( t1 )
	{
		if ( ( ! input ) || ( ! inputSize ) )
		{
			return ( USB2SC_BadArgument );
		}

		bwi = *(const U8 *) input;
		input = (const U8 *) input + 1;
		inputSize--;
		operation = operation == USB2SCC_ExchangeT1TPDU ? USB2SCC_ExchangeTPDU : USB2SCC_ExchangeCharacter;
	}

	if ( ( control ) && ( ! ControlInput( operation, input, inputSize ) ) )
	{
		return ( USB2SC_BadArgument );
	}

	raw = ( operation == USB2SCC_ExchangeTPDU ) || ( operation == USB2SCC_ExchangeCharacter );
	secure = operation == USB2SCC_Secure;
	set_parameters = operation == USB2SCC_SetParameters;
	parameters = input;
	voltage_input = ( operation == USB2SCC_PowerOn ) && ( checkInstance ) && ( inputSize == 1 );

	if ( ( timeoutMs > CCID_COMMAND_US / 1000U ) || ( unit >= USB2SMARTCARD_UNITS ) || ( operation > CCID_OP_CLOSE_SESSION ) ||
		( ( checkInstance ) && ( ! instance ) ) ||
		( ( outputSize ) && ( ! output ) ) || ( ( operation != USB2SCC_Exchange ) && ( operation != USB2SCC_ExchangeExtended ) &&
		  ( inputSize ) && ( ! voltage_input ) && ( ! raw ) && ( ! set_parameters ) && ( ! secure ) && ( ! control ) ) ||
		( ( secure ) && ( ! SecureTemplate( input, inputSize ) ) ) ||
		( ( raw ) && ( ( inputSize > USB2SMARTCARD_RAW_MAX ) || ( outputSize > USB2SMARTCARD_RAW_MAX ) ||
		  ( ( inputSize ) && ( ! input ) ) || ( ( ! inputSize ) && ( ! outputSize ) ) ) ) ||
		( ( set_parameters ) && ( ( ! parameters ) || ( inputSize != sizeof( *parameters ) ) ||
		  ( parameters->Protocol > 1 ) || ( parameters->Length != ( parameters->Protocol ? 7 : 5 ) ) ) ) ||
		( ( voltage_input ) && ( ( ! input ) || ( *(const U8 *) input > USB2SC_Voltage1V8 ) ) ) ||
		( ( operation == USB2SCC_Exchange ) && ( ! IsShortAPDU( input, inputSize ) ) ) )
	{
		return ( USB2SC_BadArgument );
	}

	required = 0;
	extra = 0;

	if ( operation == USB2SCC_PowerOn )
	{
		required = USB2SMARTCARD_ATR_MAX;
	}
	else if ( operation == USB2SCC_Exchange )
	{
		required = USB2SMARTCARD_APDU_RESPONSE_MAX;
	}
	else if ( operation == USB2SCC_ExchangeExtended )
	{
		required = ExtendedResponseLimit( input, inputSize );

		if ( ! required )
		{
			return ( USB2SC_BadArgument );
		}

		extra = MAX( inputSize, required );
	}
	else if ( secure )
	{
		required = USB2SMARTCARD_APDU_RESPONSE_MAX;
		extra = MAX( inputSize, required );
	}
	else if ( raw )
	{
		required = outputSize;
	}
	else if ( operation == USB2SCC_SetRateClock )
	{
		required = sizeof( struct USB2SmartCardRateClock );
	}
	else if ( ( operation == USB2SCC_Clock ) || ( operation == USB2SCC_ClockStatus ) )
	{
		required = 1;
	}
	else if ( operation == USB2SCC_Escape )
	{
		if ( outputSize > USB2SMARTCARD_RAW_MAX )
		{
			return ( USB2SC_BadArgument );
		}

		required = outputSize;
	}

	else if ( ( operation == CCID_OP_PARAMETERS ) || ( set_parameters ) || ( operation == USB2SCC_ResetParameters ) )
	{
		required = sizeof( struct USB2SmartCardParameters );
	}

	else if ( operation == CCID_OP_OPEN_SESSION )
	{
		required = sizeof( ULONG );
	}

	if ( outputSize < required )
	{
		reply->Length = required;

		return ( USB2SC_BufferTooSmall );
	}

	port = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( USB2SC_NoMemory );
	}

	command = IExec->AllocVecTags( sizeof( *command ) + extra, AVT_Type, MEMF_SHARED, AVT_Clear, 0, TAG_END );

	if ( ! command )
	{
		IExec->FreeSysObject( ASOT_PORT, port );

		return ( USB2SC_NoMemory );
	}

	command->Message.mn_ReplyPort = port;
	command->Message.mn_Length = sizeof( *command );
	command->Reply.State = USB2SC_Unknown;
	command->InputSize = voltage_input ? 0 : inputSize;
	command->T1 = t1;
	command->BWI = bwi;

	if ( ( operation == USB2SCC_Clock ) || ( operation == USB2SCC_T0Classes ) || ( operation == USB2SCC_Mechanical ) )
	{
		IExec->CopyMem( input, command->Control, inputSize );

		command->InputSize = 0;
	}
	else if ( operation == USB2SCC_SetRateClock )
	{
		struct USB2SmartCardRateClock timing;

		IExec->CopyMem( input, &timing, sizeof( timing ) );

		CCID_Write32( command->Input, timing.ClockKHz );
		CCID_Write32( command->Input + 4, timing.RateBps );

		input = NULL;
	}
	else if ( set_parameters )
	{
		command->InputSize = parameters->Length;
		command->Protocol = parameters->Protocol;
		input = parameters->Data;
	}

	command->Voltage = voltage_input ? *(const U8 *) input : USB2SC_VoltageAutomatic;
	command->OutputLimit = operation == USB2SCC_Exchange ? ShortResponseLimit( input, inputSize ) : required;
	command->Slot = slot;
	command->Session = session;
	command->BudgetUS = timeoutMs ? timeoutMs * 1000U : CCID_COMMAND_US;
	command->Operation = operation;
	command->Result = USB2SC_NoReader;
	queued = FALSE;

	if ( ( command->InputSize ) && ( input ) )
	{
		IExec->CopyMem( input, extra ? (PTR) ( command + 1 ) : command->Input, command->InputSize );
	}

	IExec->ObtainSemaphore( & base->Lock );

	reader = base->Readers[unit];

	if ( ( reader ) && ( ( ! checkInstance ) || ( reader->Instance == instance ) ) )
	{
		if ( slot < reader->Info.Slots )
		{
			IExec->PutMsg( reader->Commands, & command->Message );

			queued = TRUE;
		}
		else
		{
			command->Result = USB2SC_BadArgument;
		}
	}

	IExec->ReleaseSemaphore( & base->Lock );

	if ( queued )
	{
		if ( ( session ) && ( operation != CCID_OP_CLOSE_SESSION ) )
		{
			signals = ( 1UL << port->mp_SigBit ) | SIGBREAKF_CTRL_C;

			while ( ! IExec->GetMsg( port ) )
			{
				if ( IExec->Wait( signals ) & SIGBREAKF_CTRL_C )
				{
					IExec->ObtainSemaphore( &base->Lock );

					command->Cancelled = TRUE;
					reader = base->Readers[unit];

					if ( ( reader ) && ( reader->Instance == instance ) )
					{
						IExec->Signal( reader->Owner, 1UL << reader->Commands->mp_SigBit );
					}

					IExec->ReleaseSemaphore( &base->Lock );
				}
			}
		}
		else
		{
			IExec->WaitPort( port );

			IExec->GetMsg( port );
		}

		*reply = command->Reply;

		if ( ( command->Result == USB2SC_Okay ) && ( reply->Length ) )
		{
			IExec->CopyMem( extra ? (PTR) ( command + 1 ) : command->Output, output, reply->Length );
		}
	}

	IExec->FreeSysObject( ASOT_PORT, port );

	result = command->Result;

	IExec->FreeVec( command );

	return ( result );
}

// --

LONG
SmartCard_Command( struct USB2SmartCardIFace *Self, ULONG unit, ULONG slot,
	enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply )
{
	return ( Command( (PTR) Self->Data.LibBase, unit, 0, slot, (U32) operation <= USB2SCC_Exchange ? (U32) operation : ~0U,
		input, inputSize, output, outputSize, reply, FALSE, 0, 0 ) );
}

// --

LONG
SmartCard_CommandInstance( struct USB2SmartCardIFace *Self, ULONG unit, ULONG instance, ULONG slot,
	enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply )
{
	return ( Command( (PTR) Self->Data.LibBase, unit, instance, slot, (U32) operation <= USB2SCC_GetParameters ? (U32) operation : ~0U,
		input, inputSize, output, outputSize, reply, TRUE, 0, 0 ) );
}

// --
LONG
SmartCard_GetParameters( struct USB2SmartCardParametersIFace *Self, ULONG unit, ULONG instance,
	ULONG slot, struct USB2SmartCardParameters *parameters, struct USB2SmartCardReply *reply )
{
	return ( Command( (PTR) Self->Data.LibBase, unit, instance, slot, CCID_OP_PARAMETERS,
		NULL, 0, parameters, sizeof( *parameters ), reply, TRUE, 0, 0 ) );
}

// --

LONG
SmartCard_OpenSession( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance, ULONG slot, ULONG *session )
{
	struct USB2SmartCardReply reply;

	if ( ! session )
	{
		return ( USB2SC_BadArgument );
	}

	*session = 0;

	return ( Command( (PTR) Self->Data.LibBase, unit, instance, slot, CCID_OP_OPEN_SESSION,
		NULL, 0, session, sizeof( *session ), &reply, TRUE, 0, 0 ) );
}

// --

LONG
SmartCard_CloseSession( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance, ULONG slot, ULONG session )
{
	struct USB2SmartCardReply reply;

	if ( ! session )
	{
		return ( USB2SC_BadArgument );
	}

	return ( Command( (PTR) Self->Data.LibBase, unit, instance, slot, CCID_OP_CLOSE_SESSION,
		NULL, 0, NULL, 0, &reply, TRUE, session, 0 ) );
}

// --

LONG
SmartCard_CommandSession( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance, ULONG slot,
	ULONG session, enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply, ULONG timeoutMs )
{
	if ( ! session )
	{
		return ( USB2SC_BadArgument );
	}

	return ( Command( (PTR) Self->Data.LibBase, unit, instance, slot,
		(U32) operation <= USB2SCC_GetParameters ? (U32) operation : ~0U,
		input, inputSize, output, outputSize, reply, TRUE, session, timeoutMs ) );
}

// --
