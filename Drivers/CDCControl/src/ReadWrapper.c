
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
CDC_ReadWrapper( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request )
{
	U32 size;
	S32 reset;

	if ( ! channel->WrapperSize )
	{
		if ( ! CDC_ReadBytes( cdc, channel, channel->WrapperHeader, USB2_CDC_WRAPPER_HEADER_SIZE, &reset, FALSE, request ) )
		{
			if ( reset )
			{
				channel->ISDNWrapperFault = TRUE;
			}

			return ( USB2_CDC_IO_ERROR );
		}

		size = channel->WrapperHeader[0] | ( (U32) channel->WrapperHeader[1] << 8 );

		if ( size < USB2_CDC_WRAPPER_HEADER_SIZE )
		{
			channel->ISDNWrapperFault = TRUE;

			return ( USB2_CDC_IO_ERROR );
		}

		channel->WrapperSize = size;
	}

	size = channel->WrapperSize;

	if ( request->Length < size )
	{
		request->Actual = size;

		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( channel->WrapperHeader, request->Data, USB2_CDC_WRAPPER_HEADER_SIZE );

	if ( ! CDC_ReadBytes( cdc, channel, request->Data + USB2_CDC_WRAPPER_HEADER_SIZE,
		size - USB2_CDC_WRAPPER_HEADER_SIZE, &reset, FALSE, request ) )
	{
		channel->ISDNWrapperFault = TRUE;

		return ( USB2_CDC_IO_ERROR );
	}

	channel->WrapperSize = 0;
	request->Actual = size;

	return ( USB2_CDC_OK );
}

// --
