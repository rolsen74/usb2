
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

static S32
ValidNotice( U8 subclass, const U8 *data, U32 length )
{
	if ( subclass == 0x09 )
	{
		return ( ( data[1] == 0x01 ) && ( ! data[2] ) && ( ! data[3] ) && ( length == 8 ) );
	}

	if ( subclass == 0x0a )
	{
		return ( ( data[1] >= 0x40 ) && ( data[1] <= 0x5f ) );
	}

	return ( TRUE );
}

// --

S32
CDC_Notify( struct CDCInterface *cdc, struct CDCRequest *request )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 *data;
	U32 length;
	S32 result;

	if ( ( cdc->Info.SubClass != 0x01 ) && ( cdc->Info.SubClass != 0x03 ) &&
		( cdc->Info.SubClass != 0x04 ) && ( cdc->Info.SubClass != 0x05 ) &&
		( cdc->Info.SubClass != 0x07 ) && ( cdc->Info.SubClass != 0x09 ) &&
		( cdc->Info.SubClass != 0x0a ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	resource = cdc->USB->USB2_EPRes_ObtainTags( cdc->Registration, USB2Tag_EPRes_InterfaceNr, cdc->Info.InterfaceNumber,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_BufferSize, 256, USB2Tag_EPRes_AllowShortPackets, TRUE, TAG_END );

	if ( ! resource )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	io = resource->IORequests[0];
	data = resource->Buffers[0];
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = resource->BufferSize;
	io->io_TimeOut = CDC_TIMEOUT;
	result = USB2_CDC_IO_ERROR;

	if ( ( ! IExec->DoIO( (PTR) io ) ) && ( io->io_Actual >= 8 ) &&
		( data[0] == 0xa1 ) && ( data[4] == cdc->Info.InterfaceNumber ) && ( ! data[5] ) )
	{
		length = 8 + ( data[6] | ( (U32) data[7] << 8 ) );

		if ( ( length <= io->io_Actual ) && ( ValidNotice( cdc->Info.SubClass, data, length ) ) )
		{
			request->Actual = length;
			result = USB2_CDC_SHORT_BUFFER;

			if ( length <= request->Length )
			{
				IExec->CopyMem( data, request->Data, length );

				result = USB2_CDC_OK;
			}
		}
	}

	cdc->USB->USB2_EPRes_Release( resource );

	return ( result );
}

// --
