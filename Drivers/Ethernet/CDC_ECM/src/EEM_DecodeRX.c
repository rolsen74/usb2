
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static S32
EEM_EchoReply( struct devUnit *unit, const U8 *data, U32 length )
{
	struct USB2IFace *usb2;
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 *buffer;
	S32 result;

	usb2 = unit->unit_IUSB2;

	resource = usb2->USB2_EPRes_ObtainTags( unit->unit_USBRegister,
		USB2Tag_EPRes_InterfaceNr, unit->unit_USBInterface->IFC_Num,
		USB2Tag_EPRes_EPDirection, EPADR_Dir_Out, USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
		USB2Tag_EPRes_BufferSize, length + 4, TAG_END );

	if ( ! resource )
	{
		return ( FALSE );
	}

	io = resource->IORequests[0];
	buffer = resource->Buffers[0];

	CDC_Put16( buffer, 0x8800 | length );

	memcpy( buffer + 2, data, length );

	length += 2;

	if ( ! ( length % resource->EndPointMax ) )
	{
		CDC_Put16( buffer + length, 0 );

		length += 2;
	}

	io->io_Command = CMD_WRITE;
	io->io_Data = buffer;
	io->io_Length = length;
	io->io_TimeOut = 1000000;

	result = ( ( ! IExec->DoIO( (PTR) io ) ) && ( io->io_Actual == length ) );

	usb2->USB2_EPRes_Release( resource );

	return ( result );
}

// --

S32
EEM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size )
{
	U32 header;
	U32 length;
	U32 command;
	U32 crc;

	while( size >= 2 )
	{
		header = CDC_Get16( buffer );
		buffer += 2;
		size -= 2;

		if ( header & 0x8000 )
		{
			if ( header & 0x4000 )
			{
				return ( FALSE );
			}

			command = ( header >> 11 ) & 7;

			if ( command > 1 )
			{
				continue;
			}

			length = header & 0x07ff;

			if ( ( length > size ) || ( ( ! command ) && ( ! EEM_EchoReply( unit, buffer, length ) ) ) )
			{
				return ( FALSE );
			}
		}
		else
		{
			if ( ! header )
			{
				continue;
			}

			length = header & 0x3fff;

			if ( ( length < 18 ) || ( length > ETHERNET_MTU + 4 ) || ( length > size ) )
			{
				return ( FALSE );
			}

			crc = CDC_Get32( buffer + length - 4 );

			if ( header & 0x4000 )
			{
				if ( crc != CDC_EthernetCRC( buffer, length - 4 ) )
				{
					return ( FALSE );
				}
			}
			else if ( crc != 0xefbeaddeU )
			{
				return ( FALSE );
			}

			ReadPacket( unit, buffer, length - 4 );
		}

		buffer += length;
		size -= length;
	}

	return ( size == 0 );
}

// --
