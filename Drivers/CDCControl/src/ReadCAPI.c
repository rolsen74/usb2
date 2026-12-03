
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include <dos/dos.h>

// --

#define CAPI_HEADER_SIZE 8
#define CAPI_DATA_LENGTH_OFFSET 16
#define CAPI_DATA_MESSAGE_SIZE 22

// --

static S32
HasInlineData( const U8 *data )
{
	return ( ( data[4] == 0x86 ) && ( ( data[5] == 0x80 ) || ( data[5] == 0x82 ) ) );
}

// --

static U32
MessageSize( const U8 *data, U32 available )
{
	U32 size;

	if ( available < CAPI_HEADER_SIZE )
	{
		return ( 0 );
	}

	size = data[0] | ( (U32) data[1] << 8 );

	if ( size < CAPI_HEADER_SIZE )
	{
		return ( 0 );
	}

	if ( HasInlineData( data ) )
	{
		if ( ( size < CAPI_DATA_MESSAGE_SIZE ) || ( available < CDC_CAPI_PREFIX_SIZE ) )
		{
			return ( 0 );
		}

		// USB carries the data after the message instead of using its pointer field.
		size += data[CAPI_DATA_LENGTH_OFFSET] | ( (U32) data[CAPI_DATA_LENGTH_OFFSET + 1] << 8 );
	}

	return ( size );
}

// --

S32
CDC_ValidCAPIMessage( const U8 *data, U32 length )
{
	return ( ( length >= CAPI_HEADER_SIZE ) && ( MessageSize( data, length ) == length ) );
}

// --

S32
CDC_WaitCAPIRead( struct CDCInterface *cdc, struct CDCChannel *channel, struct USB2_IORequest *io )
{
	struct CDCRequest *request;

	U32 signals;
	S32 error;

	signals = channel->In->MsgPortBit | cdc->Registration->Stack_MsgPortBit |
		( 1UL << cdc->Commands->mp_SigBit ) | SIGBREAKF_CTRL_C;
	cdc->CAPIReadPending = TRUE;

	IExec->SendIO( (PTR) io );

	while ( ( ! cdc->CAPIOutOfSync ) && ( ! CDC_CheckStop( cdc ) ) && ( ! IExec->CheckIO( (PTR) io ) ) )
	{
		request = (PTR) IExec->GetMsg( cdc->Commands );

		if ( request )
		{
			request->Result = USB2_CDC_IO_ERROR;

			if ( ( request->Command.Operation == USB2_CDC_READ ) ||
				( request->Command.Operation == USB2_CDC_DESCRIPTORS ) ||
				( ( request->Command.Operation == USB2_CDC_SEND ) &&
				  ( request->Command.DataInterface == channel->Number ) && ( request->Command.Alternate == channel->Alternate ) ) )
			{
				request->Result = CDC_Execute( cdc, request );
			}
			else if ( request->Command.Operation == USB2_CDC_IDLE )
			{
				cdc->CAPIOutOfSync = TRUE;
			}

			IExec->ReplyMsg( &request->Message );
		}
		else
		{
			if ( IExec->Wait( signals ) & SIGBREAKF_CTRL_C )
			{
				cdc->Stopped = TRUE;
			}
		}
	}

	if ( ! IExec->CheckIO( (PTR) io ) )
	{
		IExec->AbortIO( (PTR) io );
	}

	error = IExec->WaitIO( (PTR) io );

	cdc->CAPIReadPending = FALSE;

	return ( ( ( cdc->CAPIOutOfSync ) || ( cdc->Stopped ) ) ? IOERR_ABORTED : error );
}

// --

S32
CDC_ReadCAPI( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request )
{
	U32 prefix;
	U32 size;
	S32 reset;

	if ( ! channel->CAPISize )
	{
		if ( ! CDC_ReadBytes( cdc, channel, channel->CAPIPrefix, CAPI_HEADER_SIZE, &reset, TRUE, NULL ) )
		{
			if ( reset )
			{
				goto lost;
			}

			return ( USB2_CDC_IO_ERROR );
		}

		prefix = CAPI_HEADER_SIZE;

		if ( HasInlineData( channel->CAPIPrefix ) )
		{
			size = channel->CAPIPrefix[0] | ( (U32) channel->CAPIPrefix[1] << 8 );

			if ( size < CAPI_DATA_MESSAGE_SIZE )
			{
				goto lost;
			}

			if ( ! CDC_ReadBytes( cdc, channel, channel->CAPIPrefix + prefix, CDC_CAPI_PREFIX_SIZE - prefix, &reset, FALSE, NULL ) )
			{
				goto lost;
			}

			prefix = CDC_CAPI_PREFIX_SIZE;
		}

		size = MessageSize( channel->CAPIPrefix, prefix );

		if ( ! size )
		{
			goto lost;
		}

		channel->CAPIPrefixSize = prefix;
		channel->CAPISize = size;
	}

	size = channel->CAPISize;
	prefix = channel->CAPIPrefixSize;

	if ( request->Length < size )
	{
		request->Actual = size;

		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( channel->CAPIPrefix, request->Data, prefix );

	if ( ! CDC_ReadBytes( cdc, channel, request->Data + prefix, size - prefix, &reset, FALSE, NULL ) )
	{
		goto lost;
	}

	channel->CAPISize = 0;
	request->Actual = size;

	return ( USB2_CDC_OK );

lost:
	// An endpoint reopen does not reset a CAPI message stream.
	cdc->CAPIOutOfSync = TRUE;

	CDC_Idle( cdc );

	return ( USB2_CDC_IO_ERROR );
}

// --
