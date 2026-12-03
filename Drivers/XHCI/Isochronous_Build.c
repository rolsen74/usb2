/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "XHCI.h"

// --

SEC_CODE S32
XHCI_Isochronous_Build ( struct USB2_HCDNode * hn, struct RealRequest * req )
{
	struct XHCI_Slot *		   slot;
	struct XHCI_Ring *		   ring;
	struct XHCI_Buffer *	   buffer;
	struct XHCI_State *		   state;
	struct USB2_EndPointNode * ep;
	struct RealRequest *	   active;

	U32	  index;
	U32	  direction;
	U32	  count;
	U32	  packet;
	U32	  dci;
	U32	  length;
	U32	  extra;
	U32	  offset;
	U32	  size;
	U32	  capacity;
	U32	  packet_size;
	U32	  last_packet;
	U32	  packets_per_burst;
	U32	  burst_fields;
	U32	  step;
	U32	  alignment;
	U32	  first;
	U32	  microframe;
	U32	  schedule;
	S32	  scheduled;
	S32	  continuation;
	U16 * lengths;

	ep		  = req->req_EndPoint;
	length	  = req->req_Public.io_Length;
	direction = req->req_Public.io_Command == CMD_READ;
	lengths	  = direction ? NULL : req->req_Public.io_IsoPacketLengths;
	packet	  = ep->ep_MaxPacketSize;
	extra	  = ep->ep_Transactions - 1;
	state	  = hn->hn_HCD.XHCI.State;
	active	  = ep->ep_Request_Active;
	scheduled = ( req->req_Public.io_IsoPacketLengths ) &&
		( req->req_Public.io_IsoFlags & ( USB2_ISO_STREAM_START | USB2_ISO_CONTINUE ) );
	continuation = ( scheduled ) && ( req->req_Public.io_IsoFlags & USB2_ISO_CONTINUE );

	if ( ( ! length ) || ( ! req->req_Public.io_Data ) || ( ! packet ) || ( packet > 1024 )
		 || ( extra && ( ( extra > 2 ) || ( req->req_Function->fkt_Speed != USBSPEED_High ) ) ) )
	{
		req->req_Public.io_Error = USB2Err_Stack_InvalidStructure;

		return ( TRUE );
	}

	packet_size = packet;
	packet *= extra + 1;
	capacity = packet;
	packets_per_burst = extra + 1;

	if ( req->req_Function->fkt_Speed == USBSPEED_Super )
	{
		capacity = ep->ep_SS_IsoCapacity;
		packets_per_burst = ep->ep_SS_IsoBurst + 1;

		if ( ep->ep_SS_IsoBurst )
		{
			packet = capacity;
		}

		if ( ! capacity )
		{
			req->req_Public.io_Error = USB2Err_Stack_InvalidStructure;

			return ( TRUE );
		}
	}

	count = 1 + ( length - 1 ) / packet;

	if ( ( count > 254 ) || ( req->req_Public.io_IsoPacketLengths && ( req->req_Public.io_IsoPacketCount != count ) ) )
	{
		req->req_Public.io_Error = USB2Err_Stack_InvalidStructure;

		return ( TRUE );
	}

	step = 0;
	first = 0;

	if ( scheduled )
	{
		if ( ( ! state->Contiguous_Frame_ID ) || ( ! ep->ep_Interval ) || ( ep->ep_Interval > 16 ) )
		{
			req->req_Public.io_Error = USB2Err_Stack_InvalidStructure;

			return ( TRUE );
		}

		if ( ( continuation ) && ( ( ! active ) || ( ! active->req_HCD.XHCI.Iso_Published ) ||
			( ! active->req_HCD.XHCI.Iso_Scheduled ) || ( active->req_HCD.XHCI.Iso_Quiesced ) ||
			( ( active->req_HCD.XHCI.Finished ) && ( active->req_HCD.XHCI.Completion != XHCI_CC_SUCCESS ) ) ||
			( active->req_Public.io_Error ) ) )
		{
			req->req_Public.io_Error = USB2Err_Host_IsoDiscontinuity;

			return ( TRUE );
		}

		step = ( req->req_Function->fkt_Speed == USBSPEED_Full ? 8U : 1U ) << ( ep->ep_Interval - 1 );

		if ( ( step > XHCI_ISO_FRAME_WINDOW * 8 / count ) || ( count > XHCI_ISO_PAIR_TRBS ) )
		{
			req->req_Public.io_Error = USB2Err_Stack_InvalidStructure;

			return ( TRUE );
		}
	}

	slot = XHCI_Slot_Find ( hn, req->req_Function->fkt_NotifyID );

	if ( ! slot )
	{
		req->req_Public.io_Error = USB2Err_Host_HostError;

		return ( TRUE );
	}

	dci = ep->ep_Number * 2 + ( direction ? 1 : 0 );

	if ( ! XHCI_Endpoint_Ensure ( hn, slot, ep, direction ) )
	{
		req->req_Public.io_Error = USB2Err_Host_HostError;

		return ( TRUE );
	}

	req->req_HCD.XHCI.Slot	   = slot;
	req->req_HCD.XHCI.EndPoint = dci;
	ring					   = &slot->EndPoints[dci];
	req->req_HCD.XHCI.Iso_Enqueue_Cycle = ring->Cycle;
	req->req_HCD.XHCI.First_TRB = ring->Physical + ring->Enqueue * sizeof ( struct XHCI_TRB );

	for ( index = 0, offset = 0; index < count; index++, offset += packet )
	{
		size = MIN ( capacity, length - offset );

		if ( lengths )
		{
			if ( lengths[index] > size )
			{
				req->req_Public.io_Error = USB2Err_Stack_InvalidStructure;

				return ( TRUE );
			}

			size = lengths[index];
		}

		if ( ! XHCI_Buffer_Add ( hn, req, offset, size ) )
		{
			req->req_Public.io_Error = USB2Err_Stack_NoMemory;

			return ( TRUE );
		}
	}

	if ( scheduled )
	{
		if ( continuation )
		{
			first = active->req_HCD.XHCI.Iso_Next_Microframe;
		}
		else
		{
			alignment = MAX( 8U, step );

			first = PCI_READLONG( state->Runtime + XHCI_MFINDEX ) & XHCI_MFINDEX_MASK;

			first = ( first + ( state->ISO_Lead_Frames + 2 ) * 8 + alignment - 1 ) & ~( alignment - 1 );
		}

		req->req_HCD.XHCI.Iso_First_Microframe = first;
		req->req_HCD.XHCI.Iso_Last_Microframe = first + ( count - 1 ) * step;
		req->req_HCD.XHCI.Iso_Next_Microframe = ( first + count * step ) & XHCI_MFINDEX_MASK;
		req->req_HCD.XHCI.Iso_Scheduled = TRUE;

		if ( ! XHCI_Isochronous_Window( hn, first, req->req_HCD.XHCI.Iso_Last_Microframe ) )
		{
			req->req_Public.io_Error = USB2Err_Host_IsoDiscontinuity;

			return ( TRUE );
		}
	}

	microframe = first;

	for ( buffer = req->req_HCD.XHCI.Buffers; buffer; buffer = buffer->Next )
	{
		last_packet = buffer->Length ? ( buffer->Length - 1 ) / packet_size : 0;
		burst_fields = ( ( last_packet / packets_per_burst ) << 7 ) |
			( ( last_packet % packets_per_burst ) << 16 );
		schedule = scheduled ? XHCI_TRB_FRAME_ID( microframe ) : XHCI_TRB_SIA;

		buffer->TRB_Physical	   = XHCI_Ring_Queue ( ring, buffer->Physical, 0, buffer->Length,
													   XHCI_TRB_TYPE ( XHCI_TRB_ISOCH ) | schedule | XHCI_TRB_IOC | burst_fields );
		req->req_HCD.XHCI.Last_TRB = buffer->TRB_Physical;
		microframe += step;
	}

	return ( FALSE );
}

// --
