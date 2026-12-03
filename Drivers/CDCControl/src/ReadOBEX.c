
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
CDC_ReadOBEX( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request )
{
	U32 size;
	S32 reset;

	if ( ! channel->OBEXSize )
	{
		if ( ! CDC_ReadBytes( cdc, channel, channel->OBEXHeader, sizeof( channel->OBEXHeader ), &reset, FALSE, request ) )
		{
			if ( reset )
			{
				CDC_Idle( cdc );
			}

			return ( USB2_CDC_IO_ERROR );
		}

		size = ( (U32) channel->OBEXHeader[1] << 8 ) | channel->OBEXHeader[2];

		if ( size < sizeof( channel->OBEXHeader ) )
		{
			CDC_Idle( cdc );

			return ( USB2_CDC_IO_ERROR );
		}

		channel->OBEXSize = size;
	}

	size = channel->OBEXSize;

	if ( request->Length < size )
	{
		request->Actual = size;

		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( channel->OBEXHeader, request->Data, sizeof( channel->OBEXHeader ) );

	if ( ! CDC_ReadBytes( cdc, channel, request->Data + sizeof( channel->OBEXHeader ),
		size - sizeof( channel->OBEXHeader ), &reset, FALSE, request ) )
	{
		CDC_Idle( cdc );

		return ( USB2_CDC_IO_ERROR );
	}

	channel->OBEXSize = 0;
	request->Actual = size;

	return ( USB2_CDC_OK );
}

// --
