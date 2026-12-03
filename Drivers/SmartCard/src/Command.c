
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"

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

static LONG
Command( struct SmartCardDriver *base, ULONG unit, ULONG instance, ULONG slot,
	U32 operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply, BOOL checkInstance )
{
	struct SmartCardReader *reader;
	struct SmartCardCommand *command;
	struct MsgPort *port;
	const struct USB2SmartCardParameters *parameters;

	ULONG required;
	ULONG extra;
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

	raw = ( operation == USB2SCC_ExchangeTPDU ) || ( operation == USB2SCC_ExchangeCharacter );
	secure = operation == USB2SCC_Secure;
	set_parameters = operation == USB2SCC_SetParameters;
	parameters = input;
	voltage_input = ( operation == USB2SCC_PowerOn ) && ( checkInstance ) && ( inputSize == 1 );

	if ( ( unit >= USB2SMARTCARD_UNITS ) || ( operation > CCID_OP_PARAMETERS ) ||
		( ( checkInstance ) && ( ! instance ) ) ||
		( ( outputSize ) && ( ! output ) ) || ( ( operation != USB2SCC_Exchange ) && ( operation != USB2SCC_ExchangeExtended ) &&
		  ( inputSize ) && ( ! voltage_input ) && ( ! raw ) && ( ! set_parameters ) && ( ! secure ) ) ||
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
	else if ( ( operation == CCID_OP_PARAMETERS ) || ( set_parameters ) || ( operation == USB2SCC_ResetParameters ) )
	{
		required = sizeof( struct USB2SmartCardParameters );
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
	if ( set_parameters )
	{
		command->InputSize = parameters->Length;
		command->Protocol = parameters->Protocol;
		input = parameters->Data;
	}

	command->Voltage = voltage_input ? *(const U8 *) input : USB2SC_VoltageAutomatic;
	command->OutputLimit = operation == USB2SCC_Exchange ? ShortResponseLimit( input, inputSize ) : required;
	command->Slot = slot;
	command->Operation = operation;
	command->Result = USB2SC_NoReader;
	queued = FALSE;

	if ( command->InputSize )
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
		IExec->WaitPort( port );

		IExec->GetMsg( port );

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
		input, inputSize, output, outputSize, reply, FALSE ) );
}

// --

LONG
SmartCard_CommandInstance( struct USB2SmartCardIFace *Self, ULONG unit, ULONG instance, ULONG slot,
	enum USB2SmartCardOperation operation, CONST_APTR input, ULONG inputSize,
	APTR output, ULONG outputSize, struct USB2SmartCardReply *reply )
{
	return ( Command( (PTR) Self->Data.LibBase, unit, instance, slot, (U32) operation <= USB2SCC_Secure ? (U32) operation : ~0U,
		input, inputSize, output, outputSize, reply, TRUE ) );
}

// --
LONG
SmartCard_GetParameters( struct USB2SmartCardParametersIFace *Self, ULONG unit, ULONG instance,
	ULONG slot, struct USB2SmartCardParameters *parameters, struct USB2SmartCardReply *reply )
{
	return ( Command( (PTR) Self->Data.LibBase, unit, instance, slot, CCID_OP_PARAMETERS,
		NULL, 0, parameters, sizeof( *parameters ), reply, TRUE ) );
}

// --
