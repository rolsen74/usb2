
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"
#include <dos/dos.h>
#include <devices/usb2iso.h>

// --

#define AV_ISO_READS 2
#define AV_ISO_BATCH 32

struct AVISO
{
	struct USB2_EPResource *Resource;
	U16 Lengths[AV_ISO_READS][AV_ISO_BATCH];
	U32 Pending[AV_ISO_READS];
	const U8 *Start[AV_ISO_READS];
	U32 Batch;
	U32 Period;
	U32 Queued;
	U32 AVDDGeneration;
	U32 SelectorGeneration;
	S32 Scheduled;
	S32 Playback;
};

// --

static S32
FindStream( struct AVFunction *av, struct AVRequest *request, struct USB2_AVStreamInfo *stream )
{
	const U8 *desc;
	U8 *config;
	U32 size;
	U32 length;
	U32 packet;
	U32 transactions;
	U32 capacity;
	U32 bandwidth;
	U32 best;
	U8 alternate;
	U8 subclass;
	U16 entity;
	S32 associated;
	S32 in_stream;
	S32 selected;
	S32 found;

	if ( ( av->Speed < USBSPEED_Full ) || ( av->Speed > USBSPEED_Super ) ||
		( request->StreamInterface < av->FirstInterface ) ||
		( request->StreamInterface >= (U32) av->FirstInterface + av->InterfaceCount ) ||
		( request->StreamInterface == av->Info.InterfaceNumber ) )
	{
		return ( FALSE );
	}

	config = AV_GetConfig( av, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	selected = FALSE;
	found = FALSE;
	best = ~0U;
	alternate = 0;
	subclass = 0;
	entity = 0;
	associated = FALSE;
	in_stream = FALSE;

	for ( desc = config; size; desc += length, size -= length )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			break;
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) )
		{
			in_stream = ( associated ) && ( desc[2] == request->StreamInterface ) &&
				( desc[5] == USBCLASS_AV_Device ) && ( ( desc[6] == USB2_AV_VIDEO_SUBCLASS ) ||
					( desc[6] == USB2_AV_AUDIO_SUBCLASS ) ) && ( desc[7] == USB2_AV_PROTOCOL_1_0 );
			selected = ( in_stream ) && ( desc[3] ) && ( ! request->Alternate || ( desc[3] == request->Alternate ) );

			if ( selected )
			{
				alternate = desc[3];
				subclass = desc[6];
			}
		}
		else if ( desc[1] == DSCTYPE_Interface_Association )
		{
			if ( associated )
			{
				break;
			}

			associated = ( length >= 8 ) && ( desc[2] == av->FirstInterface ) &&
				( desc[3] == av->InterfaceCount ) && ( desc[4] == USBCLASS_AV_Device ) &&
				( ! desc[5] ) && ( ! desc[6] );
		}
		else if ( ( in_stream ) && ( desc[1] == 0x24 ) && ( length == 10 ) && ( ! desc[3] ) &&
			( ( desc[2] == 3 ) || ( desc[2] == 4 ) ) )
		{
			entity = desc[4] | ( (U16) desc[5] << 8 );
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) &&
			( ( desc[2] & EPADR_Dir_In ) == request->Direction ) &&
			( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Isochronous ) &&
			( ( desc[3] & 0x30 ) != 0x10 ) && ( desc[6] ) && ( desc[6] <= 16 ) )
		{
			packet = desc[4] | ( (U32) desc[5] << 8 );
			transactions = ( ( packet >> 11 ) & 3 ) + 1;
			packet &= 0x7ff;

			if ( ( ! packet ) || ( transactions > 3 ) || ( packet > 1024 ) ||
				( ( av->Speed == USBSPEED_Full ) && ( ( packet > 1023 ) || ( transactions != 1 ) ) ) )
			{
				continue;
			}

			capacity = packet * transactions;

			if ( av->Speed == USBSPEED_Super )
			{
				capacity = USB2_SSIsoCapacity( desc + length, size - length, packet );

				if ( ( transactions != 1 ) || ( ! capacity ) )
				{
					continue;
				}

				if ( desc[length + 2] )
				{
					packet = capacity;
				}
			}
			else
			{
				packet = capacity;
			}

			bandwidth = ( capacity * 32768U ) >> ( desc[6] - 1 );

			if ( ( capacity < request->MinimumBytes ) || ( bandwidth >= best ) )
			{
				continue;
			}

			best = bandwidth;
			stream->Subclass = subclass;
			stream->Interface = request->StreamInterface;
			stream->Alternate = alternate;
			stream->Endpoint = desc[2];
			stream->Attributes = desc[3];
			stream->Interval = desc[6];
			stream->BytesPerInterval = capacity;
			stream->SlotStride = packet;
			found = TRUE;

			if ( request->Alternate )
			{
				break;
			}
		}
	}

	if ( found )
	{
		stream->Entity = entity;
	}

	IExec->FreeVec( config );

	return ( found );
}

// --

S32
AV_DescribeStream( struct AVFunction *av, struct AVRequest *request )
{
	return ( FindStream( av, request, request->Stream ) ? USB2_AV_OK : USB2_AV_BAD_ARGUMENT );
}

// --

static S32
CheckRecords( const struct AVRequest *request, U32 capacity, S32 allow_empty )
{
	const U8 *record;
	U32 remaining;
	U32 index;
	U32 length;

	record = request->Input;
	remaining = request->Size;

	for ( index = 0; index < request->Packets; index++ )
	{
		if ( remaining < 2 )
		{
			return ( FALSE );
		}

		length = record[0] | ( (U32) record[1] << 8 );

		if ( ( length > capacity ) || ( length > remaining - 2 ) || ( ! length && ! allow_empty ) )
		{
			return ( FALSE );
		}

		record += length + 2;
		remaining -= length + 2;
	}

	return ( ! remaining );
}

// --

static void
Queue( struct AVISO *iso, U32 slot, U32 packets, U32 stride, const U8 **record )
{
	struct USB2_IORequest *io;

	U8 *data;
	U32 index;
	U32 length;

	io = iso->Resource->IORequests[slot];
	data = iso->Resource->Buffers[slot];
	io->io_Command = iso->Playback ? CMD_WRITE : CMD_READ;
	io->io_Data = data;
	io->io_Length = packets * stride;
	io->io_Offset = 0;
	io->io_TimeOut = AV_TIMEOUT + iso->Period * iso->Batch * 2;
	io->io_IsoPacketLengths = iso->Lengths[slot];
	io->io_IsoPacketCount = packets;
	io->io_IsoFlags = iso->Scheduled ? ( iso->Queued ? USB2_ISO_CONTINUE : USB2_ISO_STREAM_START ) : 0;
	iso->Start[slot] = *record;

	for ( index = 0; index < packets; index++, data += stride )
	{
		if ( iso->Playback )
		{
			length = (*record)[0] | ( (U32) (*record)[1] << 8 );

			if ( length )
			{
				IExec->CopyMem( *record + 2, data, length );
			}

			*record += length + 2;
		}
		else
		{
			length = USB2_ISO_PACKET_ERROR;
		}

		iso->Lengths[slot][index] = length;
	}

	iso->Pending[slot] = packets;
	iso->Queued++;

	IExec->SendIO( (PTR) io );
}

// --

static S32
WaitBatch( struct AVFunction *av, struct AVRequest *request, struct AVISO *iso, struct USB2_IORequest *io )
{
	for ( ;; )
	{
		if ( ( AV_CheckStop( av ) ) || ( AV_Cancelled( request ) ) )
		{
			return ( AV_Cancelled( request ) ? USB2_AV_CANCELLED : USB2_AV_NO_FUNCTION );
		}

		if ( ! AV_ServiceControl( av ) )
		{
			return ( USB2_AV_IO_ERROR );
		}

		AV_ProcessRequests( av );

		if ( ( iso->AVDDGeneration != av->AVDDGeneration ) || ( iso->SelectorGeneration != av->SelectorGeneration ) )
		{
			return ( USB2_AV_CONFIG_CHANGED );
		}

		if ( ( ! av->Active ) || ( av->RecoveryFailed ) || ( av->ControlFault ) )
		{
			return ( USB2_AV_RECOVERY_FAILED );
		}

		if ( IExec->CheckIO( (PTR) io ) )
		{
			return ( USB2_AV_OK );
		}

		av->Stopped |= ( IExec->Wait( AV_ServiceMask( av ) | iso->Resource->MsgPortBit ) & SIGBREAKF_CTRL_C ) != 0;
	}
}

// --

static S32
ReadPackets( struct AVFunction *av, struct AVISO *iso, struct AVRequest *request, U32 stride )
{
	struct USB2_IORequest *io;

	const U8 *record;
	const U8 *written;
	U8 *next;
	U8 *data;
	U32 slot;
	U32 remaining;
	U32 index;
	U32 length;
	U32 count;
	S32 error;
	S32 result;

	record = request->Input;
	next = request->Output;
	remaining = request->Packets;
	result = USB2_AV_OK;

	for ( slot = 0; slot < AV_ISO_READS; slot++ )
	{
		count = MIN( iso->Batch, remaining );
		remaining -= count;

		if ( count )
		{
			Queue( iso, slot, count, stride, &record );
		}
	}

	slot = 0;

	while ( iso->Pending[slot] )
	{
		io = iso->Resource->IORequests[slot];

		result = WaitBatch( av, request, iso, io );

		if ( result )
		{
			break;
		}

		error = IExec->WaitIO( (PTR) io );

		count = iso->Pending[slot];
		iso->Pending[slot] = 0;

		if ( error )
		{
			result = error == USB2Err_Host_IsoDiscontinuity ? USB2_AV_DISCONTINUITY : USB2_AV_IO_ERROR;
			break;
		}

		if ( iso->Playback )
		{
			if ( io->io_Offset )
			{
				result = USB2_AV_DISCONTINUITY;

				break;
			}

			written = iso->Start[slot];

			for ( index = 0; index < count; index++ )
			{
				length = written[0] | ( (U32) written[1] << 8 );

				if ( iso->Lengths[slot][index] != length )
				{
					result = iso->Lengths[slot][index] == USB2_ISO_PACKET_ERROR ?
						USB2_AV_DISCONTINUITY : USB2_AV_IO_ERROR;
					break;
				}

				written += length + 2;
			}

			request->Actual = written - request->Input;

			if ( result )
			{
				break;
			}
		}
		else
		{
			data = iso->Resource->Buffers[slot];

			for ( index = 0; index < count; index++, data += stride )
			{
				length = iso->Lengths[slot][index];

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

			request->Actual = next - request->Output;
		}

		count = MIN( iso->Batch, remaining );
		remaining -= count;

		if ( count )
		{
			Queue( iso, slot, count, stride, &record );
		}

		slot = ( slot + 1 ) % AV_ISO_READS;
	}

	for ( slot = 0; slot < AV_ISO_READS; slot++ )
	{
		if ( iso->Pending[slot] )
		{
			io = iso->Resource->IORequests[slot];

			if ( ! IExec->CheckIO( (PTR) io ) )
			{
				IExec->AbortIO( (PTR) io );
			}

			IExec->WaitIO( (PTR) io );
		}
	}

	return ( result );
}

// --

static S32
SelectMode( struct AVFunction *av, struct AVRequest *capture, struct USB2_Interface *interface )
{
	static const struct AVRequest empty;

	struct AVRequest control;

	U8 value[4];
	U32 current;
	S32 result;

	if ( ! av->USB->USB2_Ifc_SetAlt( av->Registration, interface, 0 ) )
	{
		return ( USB2_AV_RECOVERY_FAILED );
	}

	IExec->CopyMem( &empty, &control, sizeof( control ) );

	control.Parent = capture;
	control.Command.Entity = capture->Entity;
	control.Command.Selector = 0x0b;
	control.Command.Type = USB2_AV_GET;
	control.Command.Property = USB2_AV_CURRENT;
	control.Output = value;
	control.Capacity = sizeof( value );

	result = AV_Exchange( av, &control );

	if ( result )
	{
		return ( result );
	}

	if ( control.Actual != sizeof( value ) )
	{
		return ( USB2_AV_BAD_RESPONSE );
	}

	if ( AV_Cancelled( capture ) )
	{
		return ( USB2_AV_CANCELLED );
	}

	current = AV_Get32( value );

	if ( current == capture->Mode )
	{
		return ( USB2_AV_OK );
	}

	value[0] = capture->Mode;
	value[1] = capture->Mode >> 8;
	value[2] = capture->Mode >> 16;
	value[3] = capture->Mode >> 24;
	control.Command.Type = USB2_AV_SET;
	control.Input = value;
	control.Size = sizeof( value );
	control.Capacity = 0;
	control.Actual = 0;
	control.Complete = FALSE;

	return ( AV_Exchange( av, &control ) );
}

// --

S32
AV_ReadStream( struct AVFunction *av, struct AVRequest *request )
{
	static const struct AVISO empty;

	struct USB2_AVStreamInfo stream;
	struct USB2_ISOContinuation limits;
	struct USB2IFace *usb;
	struct USB2_Interface *interface;
	struct AVISO iso;

	U32 hcd;
	U32 needed;
	U32 maximum;
	U32 minimum;
	S32 result;

	usb = av->USB;
	hcd = 0;

	if ( ( ! FindStream( av, request, &stream ) ) ||
		( ( request->Entity ) && ( stream.Entity ) && ( request->Entity != stream.Entity ) ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	usb->USB2_Attr_Get( av->Info.FunctionID, USB2Tag_Attr_HCDType, &hcd, sizeof( hcd ) );

	IExec->CopyMem( &empty, &iso, sizeof( iso ) );

	iso.Playback = request->Operation == AV_PLAYBACK;
	iso.Period = ( av->Speed == USBSPEED_Full ? 1000U : 125U ) << ( stream.Interval - 1 );
	iso.Batch = MIN( AV_ISO_BATCH, MAX( 1U, 16000U / iso.Period ) );

	if ( iso.Playback )
	{
		// Presupplied intervals cannot follow an asynchronous sink's feedback.
		if ( ( ( stream.Attributes & 0x0c ) == 4 ) ||
			( ! CheckRecords( request, stream.BytesPerInterval, hcd == HCDTYPE_XHCI ) ) )
		{
			return ( USB2_AV_BAD_ARGUMENT );
		}
	}
	else
	{
		needed = request->Packets * ( stream.SlotStride + 2 );

		if ( needed > request->Capacity )
		{
			request->Actual = needed;

			return ( USB2_AV_SHORT_BUFFER );
		}
	}

	if ( ( hcd == HCDTYPE_XHCI ) &&
		( usb->USB2_Attr_Get( av->Info.FunctionID, USB2Tag_Attr_ISOContinuation, &limits, sizeof( limits ) ) == sizeof( limits ) ) &&
		( stream.SlotStride <= ( iso.Playback ? limits.MaxOutCapacity : limits.MaxInCapacity ) ) )
	{
		maximum = MIN( AV_ISO_BATCH, limits.MaxPairUsecs / 2 / iso.Period );

		if ( limits.MaxBatchPackets )
		{
			maximum = MIN( maximum, limits.MaxBatchPackets );
		}

		minimum = ( limits.MinBatchUsecs + iso.Period - 1 ) / iso.Period;

		if ( ( maximum ) && ( maximum >= minimum ) )
		{
			iso.Batch = MIN( maximum, MAX( iso.Batch, minimum ) );
			iso.Scheduled = TRUE;
		}
	}

	if ( ( hcd == HCDTYPE_XHCI ) && ( ! iso.Scheduled ) && ( request->Packets > iso.Batch ) )
	{
		return ( USB2_AV_DISCONTINUITY );
	}

	if ( ( ! av->Active ) && ( ! AV_Open( av ) ) )
	{
		return ( av->RecoveryFailed ? USB2_AV_RECOVERY_FAILED : USB2_AV_IO_ERROR );
	}

	interface = usb->USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &av->Info.FunctionID, USB2Tag_Find_Class,
		USBCLASS_AV_Device, USB2Tag_Find_SubClass, stream.Subclass,
		USB2Tag_Find_InterfaceNumber, request->StreamInterface, TAG_END );

	if ( ( ! interface ) || ( ! usb->USB2_Ifc_Claim( av->Registration, interface ) ) )
	{
		return ( USB2_AV_IO_ERROR );
	}

	av->StreamEntity = request->Entity ? request->Entity : stream.Entity;
	iso.AVDDGeneration = av->AVDDGeneration;
	iso.SelectorGeneration = av->SelectorGeneration;

	result = request->Mode ? SelectMode( av, request, interface ) : USB2_AV_OK;

	if ( ( ! result ) && ( ( iso.AVDDGeneration != av->AVDDGeneration ) ||
		( iso.SelectorGeneration != av->SelectorGeneration ) ) )
	{
		result = USB2_AV_CONFIG_CHANGED;
	}

	if ( ( ! result ) && ( ! AV_Cancelled( request ) ) )
	{
		result = USB2_AV_IO_ERROR;

		if ( usb->USB2_Ifc_SetAlt( av->Registration, interface, stream.Alternate ) )
		{
			result = USB2_AV_OK;
		}
	}
	else if ( AV_Cancelled( request ) )
	{
		result = USB2_AV_CANCELLED;
	}

	if ( ! result )
	{
		iso.Resource = usb->USB2_EPRes_ObtainTags( av->Registration, USB2Tag_EPRes_InterfaceNr, request->StreamInterface,
			USB2Tag_EPRes_EndPointNr, stream.Endpoint, USB2Tag_EPRes_EPType, EPATT_Type_Isochronous,
			USB2Tag_EPRes_BufferSize, iso.Batch * stream.SlotStride, USB2Tag_EPRes_NrOfIORequest, AV_ISO_READS,
			USB2Tag_EPRes_AllowShortPackets, ! iso.Playback, TAG_END );

		result = USB2_AV_IO_ERROR;

		if ( iso.Resource )
		{
			if ( ( iso.Resource->BufferSize >= iso.Batch * stream.SlotStride ) &&
				( iso.Resource->IORequests[0]->io_Message.mn_Length >= sizeof( struct USB2_IORequest ) ) )
			{
				av->StreamIO = TRUE;

				result = ReadPackets( av, &iso, request, stream.SlotStride );

				av->StreamIO = FALSE;
			}

			usb->USB2_EPRes_Release( iso.Resource );
		}
	}

	av->StreamEntity = 0;

	if ( ( ! av->Detached ) && ( ! usb->USB2_Ifc_SetAlt( av->Registration, interface, 0 ) ) )
	{
		result = USB2_AV_RECOVERY_FAILED;
		av->RecoveryFailed = TRUE;
	}

	if ( ! usb->USB2_Ifc_Declaim( av->Registration, interface ) )
	{
		av->RecoveryFailed |= ! av->Detached;
		result = av->Detached ? USB2_AV_NO_FUNCTION : USB2_AV_RECOVERY_FAILED;
	}

	if ( ( result == USB2_AV_RECOVERY_FAILED ) || ( ( result == USB2_AV_IO_ERROR ) && ( ! av->Stopped ) ) )
	{
		if ( ! AV_Close( av ) )
		{
			result = USB2_AV_RECOVERY_FAILED;
		}
	}

	return ( result );
}

// --
