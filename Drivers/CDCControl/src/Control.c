
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

S32
CDC_Control( struct USB2CDCIFace *Self, const struct USB2_CDCInfo *target,
	const struct USB2_CDCCommand *command, U8 *data, U32 length, U32 *actual )
{
	static const struct CDCRequest empty;
	static const struct CDCISOStream empty_stream;

	struct CDCRequest request;
	struct CDCISOStream stream;

	U32 limit;
	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( ! command ) || ( ( command->Reserved ) && ( ( command->Operation != USB2_CDC_ISO_STREAM ) ||
		( command->Request != USB2_CDC_STREAM_SPLIT ) ) ) || ( ( length ) && ( ! data ) ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	limit = USB2_CDC_MAX_TRANSFER;

	if ( ( target->SubClass == 0x05 ) &&
		( ( command->Operation == USB2_CDC_SEND ) || ( command->Operation == USB2_CDC_RECEIVE ) ) )
	{
		limit = USB2_CDC_MAX_CAPI_TRANSFER;
	}
	else if ( ( target->SubClass == 0x0a ) && ( command->Operation == USB2_CDC_NOTIFY ) )
	{
		limit = USB2_CDC_MAX_MDLM_NOTICE;
	}
	else if ( ( ( target->SubClass == 0x04 ) || ( target->SubClass == 0x07 ) ) &&
		( command->Operation == USB2_CDC_ISO_DUPLEX ) )
	{
		limit = USB2_CDC_MAX_ISO_DUPLEX;
	}

	if ( length > limit )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Command = *command;
	request.Data = data;
	request.Length = length;

	if ( command->Operation == USB2_CDC_ISO_STREAM )
	{
		if ( ( length != sizeof( stream.Callbacks ) ) || ( command->Request > USB2_CDC_STREAM_ATM_FRAMED_IN ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}

		IExec->CopyMem( &empty_stream, &stream, sizeof( stream ) );

		IExec->CopyMem( data, &stream.Callbacks, length );

		if ( ( ! stream.Callbacks.Produce ) ||
			( ( command->Request != USB2_CDC_STREAM_OUT ) && ( ! stream.Callbacks.Consume ) ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}

		IExec->InitSemaphore( &stream.Lock );

		request.Stream = &stream;
	}

	result = CDC_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
