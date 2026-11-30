
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

#define AV_ISO_READS 2
#define AV_ISO_BATCH 32

struct AVStream
{
	U32 EndPoint;
	U32 Stride;
	U32 Interval;
	U32 Subclass;
};

// --

static S32
FindStream( struct AVFunction *av, const struct AVRequest *request, struct AVStream *stream, U32 speed )
{
	const U8 *desc;
	U8 *config;
	U32 size;
	U32 length;
	U32 packet;
	U32 transactions;
	S32 associated;
	S32 selected;
	S32 found;

	if ( ( av->USB->USB2_Attr_Get( av->Info.FunctionID, USB2Tag_Attr_ConfigSize,
		&size, sizeof( size ) ) != sizeof( size ) ) || ( size < 9 ) || ( size > 65535 ) )
	{
		return ( FALSE );
	}

	config = IExec->AllocVecTags( size, TAG_END );

	if ( ! config )
	{
		return ( FALSE );
	}

	associated = FALSE;
	selected = FALSE;
	found = FALSE;

	if ( av->USB->USB2_Attr_Get( av->Info.FunctionID, USB2Tag_Attr_ConfigDesc, config, size ) != size )
	{
		goto bailout;
	}

	for ( desc = config; size; desc += length, size -= length )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			found = FALSE;

			break;
		}

		if ( ( desc[1] == DSCTYPE_Interface_Association ) && ( length >= 8 ) )
		{
			associated = ( desc[2] == av->Info.InterfaceNumber ) && ( desc[4] == USBCLASS_AV_Device ) &&
				( request->StreamInterface > desc[2] ) && ( request->StreamInterface < (U32) desc[2] + desc[3] );
			selected = FALSE;
		}
		else if ( ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) )
		{
			selected = ( associated ) && ( desc[2] == request->StreamInterface ) &&
				( desc[3] == request->Alternate ) && ( desc[5] == USBCLASS_AV_Device ) &&
				( ( desc[6] == USB2_AV_VIDEO_SUBCLASS ) || ( desc[6] == USB2_AV_AUDIO_SUBCLASS ) ) &&
				( desc[7] == USB2_AV_PROTOCOL_1_0 );

			if ( selected )
			{
				stream->Subclass = desc[6];
			}
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) &&
			( desc[2] & EPADR_Dir_In ) && ( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Isochronous ) &&
			( ( desc[3] & 0x30 ) != 0x10 ) && ( desc[6] ) && ( desc[6] <= 16 ) )
		{
			packet = desc[4] | ( (U32) desc[5] << 8 );
			transactions = ( ( packet >> 11 ) & 3 ) + 1;
			packet &= 0x7ff;

			if ( ( ! packet ) || ( transactions > 3 ) || ( packet > 1024 ) ||
				( ( speed == USBSPEED_Full ) && ( ( packet > 1023 ) || ( transactions != 1 ) ) ) )
			{
				break;
			}

			stream->EndPoint = desc[2];
			stream->Interval = desc[6];
			stream->Stride = packet * transactions;
			found = TRUE;

			break;
		}
	}

bailout:
	IExec->FreeVec( config );

	return ( found );
}

// --

static void
Queue( struct USB2_EPResource *resource, U32 slot, U16 *lengths, U32 packets, U32 stride, U32 timeout )
{
	struct USB2_IORequest *io;

	U32 index;

	io = resource->IORequests[slot];
	io->io_Command = CMD_READ;
	io->io_Data = resource->Buffers[slot];
	io->io_Length = packets * stride;
	io->io_TimeOut = timeout;
	io->io_IsoPacketLengths = lengths;
	io->io_IsoPacketCount = packets;

	for ( index = 0; index < packets; index++ )
	{
		lengths[index] = USB2_ISO_PACKET_ERROR;
	}

	IExec->SendIO( (PTR) io );
}

// --

static S32
ReadPackets( struct AVFunction *av, struct USB2_EPResource *resource, struct AVRequest *request,
	U32 stride, U32 batch, U32 timeout )
{
	struct USB2_IORequest *io;

	U16 lengths[AV_ISO_READS][AV_ISO_BATCH];
	U32 pending[AV_ISO_READS];
	U8 *next;
	U8 *data;
	U32 slot;
	U32 remaining;
	U32 index;
	U32 length;
	S32 result;

	next = request->Output;
	remaining = request->Packets;
	result = USB2_AV_OK;

	for ( slot = 0; slot < AV_ISO_READS; slot++ )
	{
		pending[slot] = MIN( batch, remaining );
		remaining -= pending[slot];

		if ( pending[slot] )
		{
			Queue( resource, slot, lengths[slot], pending[slot], stride, timeout );
		}
	}

	slot = 0;

	while ( pending[slot] )
	{
		if ( AV_CheckStop( av ) )
		{
			result = USB2_AV_NO_FUNCTION;

			break;
		}

		io = resource->IORequests[slot];

		if ( IExec->WaitIO( (PTR) io ) )
		{
			pending[slot] = 0;
			result = USB2_AV_IO_ERROR;

			break;
		}

		data = resource->Buffers[slot];

		for ( index = 0; index < pending[slot]; index++, data += stride )
		{
			length = lengths[slot][index];

			if ( length > stride )
			{
				length = USB2_ISO_PACKET_ERROR;
			}

			*next++ = length;
			*next++ = length >> 8;

			if ( ( length ) && ( length != USB2_ISO_PACKET_ERROR ) )
			{
				IExec->CopyMem( data, next, length );

				next += length;
			}
		}

		pending[slot] = MIN( batch, remaining );
		remaining -= pending[slot];

		if ( pending[slot] )
		{
			Queue( resource, slot, lengths[slot], pending[slot], stride, timeout );
		}

		slot = ( slot + 1 ) % AV_ISO_READS;
	}

	for ( slot = 0; slot < AV_ISO_READS; slot++ )
	{
		if ( pending[slot] )
		{
			io = resource->IORequests[slot];

			if ( ! IExec->CheckIO( (PTR) io ) )
			{
				IExec->AbortIO( (PTR) io );
			}

			IExec->WaitIO( (PTR) io );
		}
	}

	request->Actual = next - request->Output;

	return ( result );
}

// --

S32
AV_ReadStream( struct AVFunction *av, struct AVRequest *request )
{
	struct AVStream stream;
	struct USB2IFace *usb;
	struct USB2_Interface *interface;
	struct USB2_EPResource *resource;

	U32 speed;
	U32 batch;
	U32 period;
	U32 timeout;
	U32 needed;
	S32 result;

	usb = av->USB;
	stream.Subclass = 0;

	if ( ( usb->USB2_Attr_Get( av->Info.FunctionID, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) != sizeof( speed ) ) ||
		( ( speed != USBSPEED_High ) && ( speed != USBSPEED_Full ) ) ||
		( ! FindStream( av, request, &stream, speed ) ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	needed = request->Packets * ( stream.Stride + 2 );

	if ( needed > request->Capacity )
	{
		request->Actual = needed;

		return ( USB2_AV_SHORT_BUFFER );
	}

	if ( ( ! av->Active ) && ( ! AV_Open( av ) ) )
	{
		return ( USB2_AV_IO_ERROR );
	}

	interface = usb->USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &av->Info.FunctionID, USB2Tag_Find_Class,
		USBCLASS_AV_Device, USB2Tag_Find_SubClass, stream.Subclass,
		USB2Tag_Find_InterfaceNumber, request->StreamInterface, TAG_END );

	if ( ( ! interface ) || ( ! usb->USB2_Ifc_Claim( av->Registration, interface ) ) )
	{
		return ( USB2_AV_IO_ERROR );
	}

	period = ( speed == USBSPEED_High ? 125U : 1000U ) << ( stream.Interval - 1 );
	batch = MIN( AV_ISO_BATCH, MAX( 1U, 16000U / period ) );
	timeout = AV_TIMEOUT + period * batch;
	result = USB2_AV_IO_ERROR;

	if ( usb->USB2_Ifc_SetAlt( av->Registration, interface, request->Alternate ) )
	{
		resource = usb->USB2_EPRes_ObtainTags( av->Registration, USB2Tag_EPRes_InterfaceNr, request->StreamInterface,
			USB2Tag_EPRes_EndPointNr, stream.EndPoint, USB2Tag_EPRes_BufferSize, batch * stream.Stride,
			USB2Tag_EPRes_NrOfIORequest, AV_ISO_READS, USB2Tag_EPRes_AllowShortPackets, TRUE, TAG_END );

		if ( resource )
		{
			if ( ( resource->BufferSize >= batch * stream.Stride ) &&
				( resource->IORequests[0]->io_Message.mn_Length >= sizeof( struct USB2_IORequest ) ) )
			{
				result = ReadPackets( av, resource, request, stream.Stride, batch, timeout );
			}

			usb->USB2_EPRes_Release( resource );
		}

		usb->USB2_Ifc_SetAlt( av->Registration, interface, 0 );
	}

	usb->USB2_Ifc_Declaim( av->Registration, interface );

	return ( result );
}

// --
