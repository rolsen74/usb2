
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

static U32
EEM_PacketLength( U32 header )
{
	U32 length;

	if ( header & 0x8000 )
	{
		if ( header & 0x4000 )
		{
			return ( 0 );
		}

		return ( ( header & 0x3800 ) <= 0x0800 ? 2 + ( header & 0x07ff ) : 2 );
	}

	if ( ! header )
	{
		return ( 2 );
	}

	length = header & 0x3fff;

	if ( ( length < 18 ) || ( length > ETHERNET_MTU + 4 ) )
	{
		return ( 0 );
	}

	return ( 2 + length );
}

// --

static S32
EEM_DecodePacket( struct devUnit *unit, U8 *packet, U32 length )
{
	U32 header;
	U32 crc;

	header = CDC_Get16( packet );

	if ( header & 0x8000 )
	{
		if ( ! ( header & 0x3800 ) )
		{
			return ( EEM_EchoReply( unit, packet + 2, length - 2 ) );
		}
	}
	else if ( header )
	{
		crc = CDC_Get32( packet + length - 4 );

		if ( header & 0x4000 )
		{
			if ( crc != CDC_EthernetCRC( packet + 2, length - 6 ) )
			{
				return ( FALSE );
			}
		}
		else if ( crc != 0xefbeaddeU )
		{
			return ( FALSE );
		}

		ReadPacket( unit, packet + 2, length - 6 );
	}

	return ( TRUE );
}

// --

void
EEM_ResetRX( struct devUnit *unit )
{
	unit->unit_EEMPartial = 0;
	unit->unit_EEMDiscard = unit->unit_EEMTransferContinues;
}

// --

void
EEM_RXLost( struct devUnit *unit, const struct USB2_IORequest *io )
{
	if ( unit->unit_CDCSubclass != CDC_SUBCLASS_EEM )
	{
		return;
	}

	if ( io->io_Error )
	{
		unit->unit_EEMTransferContinues |= io->io_Actual != 0;
	}
	else
	{
		unit->unit_EEMTransferContinues = io->io_Actual >= io->io_Length;
	}

	EEM_ResetRX( unit );
}

// --

S32
EEM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size )
{
	U8 *packet;
	U32 length;
	U32 count;
	S32 short_read;
	S32 valid;

	short_read = size < unit->unit_USBBulkIn->BufferSize;
	valid = TRUE;
	packet = unit->unit_EEMPacket;
	unit->unit_EEMTransferContinues = ! short_read;

	if ( unit->unit_EEMDiscard )
	{
		unit->unit_EEMDiscard = ! short_read;

		return ( TRUE );
	}

	while( size )
	{
		if ( ( ! unit->unit_EEMPartial ) && ( size >= 2 ) )
		{
			length = EEM_PacketLength( CDC_Get16( buffer ) );

			if ( ! length )
			{
				goto malformed;
			}

			if ( length <= size )
			{
				if ( ! EEM_DecodePacket( unit, buffer, length ) )
				{
					valid = FALSE;
				}

				size -= length;
				buffer += length;

				continue;
			}
		}

		if ( unit->unit_EEMPartial < 2 )
		{
			count = MIN( size, 2U - unit->unit_EEMPartial );

			memcpy( packet + unit->unit_EEMPartial, buffer, count );

			unit->unit_EEMPartial += count;
			buffer += count;
			size -= count;

			if ( unit->unit_EEMPartial < 2 )
			{
				break;
			}
		}

		length = EEM_PacketLength( CDC_Get16( packet ) );

		if ( ! length )
		{
			goto malformed;
		}

		count = MIN( size, length - unit->unit_EEMPartial );

		memcpy( packet + unit->unit_EEMPartial, buffer, count );

		unit->unit_EEMPartial += count;
		buffer += count;
		size -= count;

		if ( unit->unit_EEMPartial == length )
		{
			if ( ! EEM_DecodePacket( unit, packet, length ) )
			{
				valid = FALSE;
			}

			unit->unit_EEMPartial = 0;
		}
	}

	if ( ( short_read ) && ( unit->unit_EEMPartial ) )
	{
		unit->unit_EEMPartial = 0;
		valid = FALSE;
	}

	return ( valid );

malformed:
	unit->unit_EEMPartial = 0;
	unit->unit_EEMDiscard = ! short_read;

	return ( FALSE );
}

// --
