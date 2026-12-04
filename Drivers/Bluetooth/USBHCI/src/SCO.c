
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include <interfaces/bluetooth2sco.h>

// --

struct SCOAlternate
{
	U16 InSize;
	U16 OutSize;
	U8 Interface;
	U8 Alternate;
	U8 In;
	U8 Out;
};

// --

static void
ChooseAlternate( struct SCOAlternate *selected, const struct SCOAlternate *candidate, U32 minimum )
{
	if ( ( candidate->InSize >= minimum ) && ( candidate->OutSize >= minimum ) &&
		( ( ! selected->Alternate ) || ( candidate->InSize + candidate->OutSize < selected->InSize + selected->OutSize ) ) )
	{
		*selected = *candidate;
	}
}

// --

static S32
FindAlternate( struct USB2_DriverMessage *message, U32 minimum, struct SCOAlternate *selected )
{
	struct SCOAlternate candidate;

	const U8 *descriptor;
	U32 size;
	U32 scan;
	U32 length;
	U32 primary;
	U32 companion;
	U32 groupEnd;
	U32 speed;
	U32 interval;
	U32 packet;
	U8 address;
	S32 standalone;
	S32 scope;

	descriptor = (PTR) message->ConfigDescriptors;
	primary = message->Interface->IFC_Num;
	companion = primary + 1U;
	groupEnd = 0;
	standalone = FALSE;
	scope = FALSE;

	if ( ( ! descriptor ) || ( companion > 255 ) ||
		( message->IUSB2->USB2_Attr_Get( message->Interface->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) ) ||
		( message->IUSB2->USB2_Attr_Get( message->Interface->FKT_ID, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) != sizeof( speed ) ) ||
		( ( speed != USBSPEED_Full ) && ( speed != USBSPEED_High ) ) )
	{
		return ( FALSE );
	}

	interval = speed == USBSPEED_High ? 4 : 1;

	for ( scan = 0; size - scan >= 2; scan += length )
	{
		length = descriptor[scan];

		if ( ( length < 2 ) || ( length > size - scan ) )
		{
			return ( FALSE );
		}

		if ( ( descriptor[scan + 1] == DSCTYPE_Configuration ) && ( length >= 9 ) )
		{
			standalone = ( descriptor[scan + 4] == 2 ) && ( ! primary );
		}
		else if ( ( descriptor[scan + 1] == DSCTYPE_Interface_Association ) && ( length >= 8 ) &&
			( descriptor[scan + 2] <= primary ) && ( primary < (U32) descriptor[scan + 2] + descriptor[scan + 3] ) )
		{
			if ( ( groupEnd ) || ( descriptor[scan + 2] != primary ) || ( descriptor[scan + 3] < 2 ) ||
				( descriptor[scan + 4] != USBCLASS_Wireless_Controller ) ||
				( descriptor[scan + 5] != 1 ) || ( descriptor[scan + 6] != 1 ) )
			{
				return ( FALSE );
			}

			groupEnd = primary + descriptor[scan + 3];
		}
	}

	if ( ( scan != size ) || ( ( ! groupEnd ) && ( ! standalone ) ) )
	{
		return ( FALSE );
	}

	*selected = (struct SCOAlternate) { 0 };
	candidate = (struct SCOAlternate) { 0 };

	while ( size >= 2 )
	{
		length = descriptor[0];

		if ( descriptor[1] == DSCTYPE_Interface )
		{
			if ( scope )
			{
				ChooseAlternate( selected, &candidate, minimum );
			}

			candidate = (struct SCOAlternate) { 0 };
			scope = ( length >= 9 ) && ( descriptor[2] == companion ) && ( descriptor[3] ) &&
				( descriptor[4] == 2 ) && ( descriptor[5] == USBCLASS_Wireless_Controller ) &&
				( descriptor[6] == 1 ) && ( descriptor[7] == 1 );

			if ( scope )
			{
				candidate.Interface = companion;
				candidate.Alternate = descriptor[3];
			}
		}
		else if ( ( scope ) && ( descriptor[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( ( descriptor[3] & EPATT_Type_Mask ) != EPATT_Type_Isochronous ) ||
				( descriptor[6] != interval ) || ( ! ( descriptor[2] & 15 ) ) || ( descriptor[2] & 0x70 ) )
			{
				scope = FALSE;
			}
			else
			{
				address = descriptor[2];
				packet = descriptor[4] | ( (U32) descriptor[5] << 8 );

				if ( ( ! packet ) || ( packet > ( speed == USBSPEED_High ? 1024U : 1023U ) ) )
				{
					scope = FALSE;
				}
				else if ( address & EPADR_Dir_Mask )
				{
					scope = ! candidate.In;
					candidate.In = address;
					candidate.InSize = packet;
				}
				else
				{
					scope = ! candidate.Out;
					candidate.Out = address;
					candidate.OutSize = packet;
				}
			}
		}

		descriptor += length;
		size -= length;
	}

	if ( scope )
	{
		ChooseAlternate( selected, &candidate, minimum );
	}

	return ( selected->Alternate != 0 );
}

// --

S32
BTUSB_HasSCO( struct USB2_DriverMessage *message )
{
	struct SCOAlternate alternate;

	return ( FindAlternate( message, 1, &alternate ) );
}

// --

static struct USB2_EPResource *
OpenEndpoint( struct BTUSB *usb, U32 interface, U32 address, U32 stride )
{
	struct USB2_EPResource *resource;

	resource = usb->USB2->USB2_EPRes_ObtainTags( usb->Registration, USB2Tag_EPRes_InterfaceNr, interface,
		USB2Tag_EPRes_EndPointNr, address, USB2Tag_EPRes_EPType, EPATT_Type_Isochronous,
		USB2Tag_EPRes_BufferSize, stride * BT_SCO_MAX_INTERVALS, USB2Tag_EPRes_NrOfIORequest, (U32) BTUSB_SCO_QUEUE_DEPTH, TAG_END );

	if ( ( resource ) && ( ( resource->EndPointMax != stride ) || ( ! resource->IORequests ) ||
		( ! resource->IORequests[0] ) || ( ! resource->IORequests[1] ) ||
		( ! resource->Buffers ) || ( ! resource->Buffers[0] ) || ( ! resource->Buffers[1] ) ||
		( resource->BufferSize < stride * BT_SCO_MAX_INTERVALS ) ) )
	{
		usb->USB2->USB2_EPRes_Release( resource );

		resource = NULL;
	}

	return ( resource );
}

// --

struct USB2_IORequest *
BTUSB_PrepareSCO( struct USB2_EPResource *endpoint, U32 slot, U16 direction, U16 *lengths, U32 count, U8 flags )
{
	struct USB2_IORequest *io;

	io = endpoint->IORequests[slot];
	io->io_Command = direction;
	io->io_Data = endpoint->Buffers[slot];
	io->io_Length = count * endpoint->EndPointMax;
	io->io_Actual = 0;
	io->io_Offset = 0;
	io->io_TimeOut = HCI_USB_TIMEOUT;
	io->io_AllowShortPackets = direction == CMD_READ;
	io->io_IsoPacketCount = count;
	io->io_IsoPacketLengths = lengths;
	io->io_IsoFlags = flags;

	return ( io );
}

// --

static S32
Transfer( PTR context, const struct BTSCOBatch *batch )
{
	struct BTUSB *usb;
	struct USB2_IORequest *in;
	struct USB2_IORequest *out;

	U8 *buffer;
	U16 lengthsIn[BT_SCO_MAX_INTERVALS];
	U16 lengthsOut[BT_SCO_MAX_INTERVALS];
	U32 index;
	U32 count;
	U32 stride;
	U32 expected;
	S32 error;
	S32 writeError;

	usb = context;
	in = NULL;
	out = NULL;
	expected = 0;
	writeError = 0;

	if ( ( ! batch ) || ( ! batch->Count ) || ( batch->Count > BT_SCO_MAX_INTERVALS ) ||
		( ( ! batch->In ) && ( ! batch->Out ) ) ||
		( ( batch->Out ) && ( ! batch->OutLengths ) ) || ( ( batch->In ) && ( ! batch->InLengths ) ) )
	{
		return ( IOERR_BADLENGTH );
	}

	error = BTUSB_StopError( usb );

	if ( error )
	{
		return ( error );
	}

	count = batch->Count;

	if ( batch->Out )
	{
		stride = usb->SCOOut->EndPointMax;

		for ( index = 0; index < count; index++ )
		{
			lengthsOut[index] = batch->OutLengths[index];

			if ( ( ! lengthsOut[index] ) || ( lengthsOut[index] > stride ) )
			{
				return ( IOERR_BADLENGTH );
			}

			expected += lengthsOut[index];
		}

		buffer = usb->SCOOut->Buffers[0];

		for ( index = 0; index < count; index++ )
		{
			CopyMem( batch->Out + index * stride, buffer + index * stride, lengthsOut[index] );
		}

		out = BTUSB_PrepareSCO( usb->SCOOut, 0, CMD_WRITE, lengthsOut, count, 0 );
	}

	if ( batch->In )
	{
		for ( index = 0; index < count; index++ )
		{
			lengthsIn[index] = USB2_ISO_PACKET_ERROR;
		}

		in = BTUSB_PrepareSCO( usb->SCOIn, 0, CMD_READ, lengthsIn, count, 0 );

		SendIO( (PTR) in );
	}

	if ( out )
	{
		SendIO( (PTR) out );

		writeError = BTUSB_Wait( usb, out );

		out->io_IsoPacketLengths = NULL;
		out->io_IsoPacketCount = 0;

		if ( ( ! writeError ) && ( out->io_Actual != expected ) )
		{
			writeError = USB2Err_Host_RuntPacket;
		}
	}

	if ( in )
	{
		error = BTUSB_Wait( usb, in );

		in->io_IsoPacketLengths = NULL;
		in->io_IsoPacketCount = 0;

		if ( ! error )
		{
			buffer = usb->SCOIn->Buffers[0];
			stride = usb->SCOIn->EndPointMax;

			for ( index = 0; index < count; index++ )
			{
				batch->InLengths[index] = lengthsIn[index] > stride ? BT_SCO_LOST_INTERVAL : lengthsIn[index];

				if ( ( lengthsIn[index] ) && ( lengthsIn[index] <= stride ) )
				{
					CopyMem( buffer + index * stride, batch->In + index * stride, lengthsIn[index] );
				}
			}
		}
	}

	return ( writeError ? writeError : error );
}

// --

enum BTHCIResult
BTUSB_RunSCO( struct BTUSB *usb, struct USB2_DriverMessage *message, struct Bluetooth2SCOIFace *sco,
	const struct BTHCITransport *hci, struct BTSCOSession *session, struct BTHCIError *error )
{
	struct USB2_Interface *interface;
	struct SCOAlternate alternate;
	struct BTSCOWire wire;
	enum BTHCIResult result;

	S32 restored;

	if ( ( ! sco ) || ( ! session->MinimumBytesPerInterval ) ||
		( ! FindAlternate( message, session->MinimumBytesPerInterval, &alternate ) ) )
	{
		return ( BT_HCI_UNSUPPORTED );
	}

	interface = usb->USB2->USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &usb->Registration->FKT_ID, USB2Tag_Find_InterfaceNumber, (U32) alternate.Interface, TAG_END );

	if ( ( ! interface ) || ( ! usb->USB2->USB2_Ifc_Claim( usb->Registration, interface ) ) )
	{
		return ( BT_HCI_CONTROLLER_BUSY );
	}

	result = BT_HCI_UNSUPPORTED;

	if ( usb->USB2->USB2_Ifc_SetAlt( usb->Registration, interface, alternate.Alternate ) )
	{
		usb->SCOIn = OpenEndpoint( usb, alternate.Interface, alternate.In, alternate.InSize );
		usb->SCOOut = OpenEndpoint( usb, alternate.Interface, alternate.Out, alternate.OutSize );

		if ( ( usb->SCOIn ) && ( usb->SCOOut ) )
		{
			wire.HCI = *hci;
			wire.InStride = alternate.InSize;
			wire.OutStride = alternate.OutSize;
			wire.Transfer = Transfer;

			wire.Stream = BTUSB_SCOBatchSize( usb, 1 ) ? BTUSB_StreamSCO : NULL;
			wire.PollEvent = BTUSB_PollEvent;

			result = sco->Run( &wire, session, error );
		}

		if ( usb->SCOIn )
		{
			usb->USB2->USB2_EPRes_Release( usb->SCOIn );

			usb->SCOIn = NULL;
		}

		if ( usb->SCOOut )
		{
			usb->USB2->USB2_EPRes_Release( usb->SCOOut );

			usb->SCOOut = NULL;
		}

		BTUSB_StopError( usb );

		if ( ! usb->Detached )
		{
			restored = usb->USB2->USB2_Ifc_SetAlt( usb->Registration, interface, 0 );

			if ( ! restored )
			{
				restored = usb->USB2->USB2_Ifc_SetAlt( usb->Registration, interface, USB2_IFC_ALT_FORCE );
			}

			if ( ! restored )
			{
				BTUSB_StopError( usb );

				if ( ! usb->Detached )
				{
					DebugPrintF( "Bluetooth USB: failed to restore SCO interface %lu to alternate 0. Reconnect the adapter.\n",
						(U32) alternate.Interface );

					result = BT_SCO_RESTORE_ERROR;
					usb->Stopping = TRUE;
				}
			}
		}
	}

	usb->USB2->USB2_Ifc_Declaim( usb->Registration, interface );

	return ( result );
}

// --
