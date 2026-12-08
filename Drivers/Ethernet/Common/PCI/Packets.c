
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIEthernet.h"

// --

#define ETH_RX_LIMIT 32U
#define ETH_TX_TIMEOUT_US 250000

// --

static BOOL
Broadcast( const U8 *address )
{
	U32 index;
	U8 bits;

	bits = 0xff;

	for( index = 0; index < ETH_ADDR_BYTES; index++ )
	{
		bits &= address[index];
	}

	return ( bits == 0xff );
}

// --

static BOOL
StationMatch( const U8 *address, const U8 *station )
{
	U32 index;

	for( index = 0; index < ETH_ADDR_BYTES; index++ )
	{
		if ( address[index] != station[index] )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static int
Filter( struct IOSana2Req *request, const U8 *data )
{
	struct PCIEthOpener *opener;

	opener = request->ios2_BufferManagement;

	return ( ( ! opener->Filter ) || ( IUtility->CallHookPkt( opener->Filter, request, (PTR) data ) ) );
}

// --

static int
CopyTo( PTR context __attribute__((unused)), struct IOSana2Req *request, const U8 *data )
{
	struct PCIEthOpener *opener;

	// Matched reads are active. The caller retains its buffer until the reply.
	opener = request->ios2_BufferManagement;

	return ( Sana2_CopyPacket( request, opener->CopyHook, opener->CopyTo, S2_CopyToBuff,
		request->ios2_Data, (PTR) data, request->ios2_DataLength ) );
}

// --

static void
Receive( struct PCIEthBase *base, U32 length )
{
	const U8 *frame;
	U32 type;
	U32 data_length;
	U32 delivered;
	U8 flags;

	frame = base->ReceiveFrame;
	flags = 0;

	if ( Broadcast( frame ) )
	{
		flags = SANA2IOF_BCAST;
	}
	else if ( frame[0] & 1 )
	{
		if ( ! Sana2_MulticastMatch( &base->Multicast, frame ) )
		{
			return;
		}

		flags = SANA2IOF_MCAST;
	}
	else if ( ! StationMatch( frame, base->Address ) )
	{
		return;
	}

	type = ( (U32) frame[12] << 8 ) | frame[13];
	data_length = length - ETH_HEADER_BYTES;

	if ( type <= ETH_PAYLOAD_BYTES )
	{
		if ( type > data_length )
		{
			base->Stats.BadData++;

			return;
		}

		data_length = type;
	}

	base->Stats.PacketsReceived++;

	delivered = Sana2_DeliverReads( &base->Reads, frame, length, type, flags, TRUE,
		SANA2_RX_LENGTH_TYPES | SANA2_RX_TRIM_PADDING, Filter, CopyTo, PCIEth_Reply, base );

	if ( ! ( delivered & SANA2_RX_TYPED ) )
	{
		base->Stats.UnknownTypesReceived++;

		Sana2_AccountType( &base->Types, type, 0, TRUE, TRUE );
	}
	else if ( delivered & SANA2_RX_COPIED )
	{
		Sana2_AccountType( &base->Types, type, data_length, TRUE, FALSE );
	}

	if ( delivered & SANA2_RX_COPY_FAILED )
	{
		PCIEth_Signal( base, S2EVENT_ERROR | S2EVENT_RX | S2EVENT_BUFF );
	}
}

// --

static U32
PrepareTransmit( struct PCIEthBase *base, struct IOSana2Req *request )
{
	struct PCIEthOpener *opener;

	U32 header;
	U32 length;
	U32 index;
	U8 *frame;

	opener = request->ios2_BufferManagement;
	header = ( request->ios2_Req.io_Flags & SANA2IOF_RAW ) ? 0 : ETH_HEADER_BYTES;
	length = request->ios2_DataLength;
	frame = base->TransmitFrame;

	if ( ( length > ETH_FRAME_BYTES - header ) || ( ( ! header ) && ( length < ETH_HEADER_BYTES ) ) )
	{
		request->ios2_Req.io_Error = S2ERR_MTU_EXCEEDED;

		return ( 0 );
	}

	if ( ( length ) && ( ! Sana2_CopyPacket( request, opener->CopyHook, opener->CopyFrom,
		S2_CopyFromBuff, frame + header, request->ios2_Data, length ) ) )
	{
		request->ios2_Req.io_Error = S2ERR_NO_RESOURCES;
		request->ios2_WireError = S2WERR_BUFF_ERROR;

		PCIEth_Signal( base, S2EVENT_ERROR | S2EVENT_TX | S2EVENT_BUFF );

		return ( 0 );
	}

	if ( header )
	{
		IExec->CopyMem( request->ios2_DstAddr, frame, ETH_ADDR_BYTES );

		IExec->CopyMem( base->Address, frame + ETH_ADDR_BYTES, ETH_ADDR_BYTES );

		frame[12] = request->ios2_PacketType >> 8;
		frame[13] = request->ios2_PacketType;
	}

	if ( request->ios2_Req.io_Command == S2_BROADCAST )
	{
		for( index = 0; index < ETH_ADDR_BYTES; index++ )
		{
			frame[index] = 0xff;
			request->ios2_DstAddr[index] = 0xff;
		}
	}

	if ( ( request->ios2_Req.io_Command == S2_MULTICAST ) &&
		( ( ! Sana2_ValidMulticastAddress( frame ) ) || ( Broadcast( frame ) ) ) )
	{
		request->ios2_Req.io_Error = S2ERR_BAD_ADDRESS;
		request->ios2_WireError = S2WERR_BAD_MULTICAST;

		return ( 0 );
	}

	length += header;
	base->TxLength = length - ETH_HEADER_BYTES;
	base->TxType = ( (U32) frame[12] << 8 ) | frame[13];

	while( length < ETH_MIN_FRAME )
	{
		frame[length++] = 0;
	}

	return ( length );
}

// --

static BOOL
TransmitExpired( struct PCIEthBase *base )
{
	struct TimeVal time;

	base->Timer->GetUpTime( &time );

	base->Timer->SubTime( &time, &base->TxStarted );

	return ( ( time.Seconds ) || ( time.Microseconds >= ETH_TX_TIMEOUT_US ) );
}

// --

static void
FinishTransmit( struct PCIEthBase *base, S32 status )
{
	struct IOSana2Req *request;

	request = base->Transmit;
	base->Transmit = NULL;

	if ( status == ETH_TX_DONE )
	{
		base->Stats.PacketsSent++;

		Sana2_AccountType( &base->Types, base->TxType, base->TxLength, FALSE, FALSE );
	}
	else
	{
		if ( request )
		{
			request->ios2_Req.io_Error = S2ERR_TX_FAILURE;
			request->ios2_WireError = S2WERR_GENERIC_ERROR;
		}

		PCIEth_Signal( base, S2EVENT_ERROR | S2EVENT_TX | S2EVENT_HARDWARE );
	}

	if ( request )
	{
		PCIEth_Reply( base, request );
	}
}

// --

SEC_CODE void
PCIEth_Poll( struct PCIEthBase *base )
{
	struct IOSana2Req *request;

	BOOL link;
	U32 index;
	U32 length;
	S32 status;

	link = Controller_Link( base );

	if ( link != base->Link )
	{
		base->Link = link;

		PCIEth_Signal( base, link ? S2EVENT_CONNECT : S2EVENT_DISCONNECT );
	}

	if ( base->Transmit )
	{
		status = Controller_PollTransmit( base );

		if ( status != ETH_TX_BUSY )
		{
			FinishTransmit( base, status );
		}
		else if ( TransmitExpired( base ) )
		{
			FinishTransmit( base, ETH_TX_FAILED );

			PCIEth_Offline( base );

			return;
		}
	}

	for( index = 0; index < ETH_RX_LIMIT; index++ )
	{
		status = Controller_Receive( base );

		if ( status == ETH_RX_EMPTY )
		{
			break;
		}

		if ( status < 0 )
		{
			base->Stats.BadData++;

			PCIEth_Signal( base, S2EVENT_ERROR | S2EVENT_RX | S2EVENT_HARDWARE );

			if ( status == ETH_RX_FAULT )
			{
				PCIEth_Offline( base );

				return;
			}
		}
		else
		{
			Receive( base, status );
		}
	}

	if ( base->Transmit )
	{
		return;
	}

	request = (PTR) IExec->RemHead( &base->Writes );

	if ( ! request )
	{
		return;
	}

	length = 0;

	if ( ! PCIEth_Cancelled( base, request ) )
	{
		length = PrepareTransmit( base, request );
	}

	if ( ( ! length ) || ( PCIEth_Cancelled( base, request ) ) )
	{
		PCIEth_Reply( base, request );

		return;
	}

	base->Transmit = request;

	base->Timer->GetUpTime( &base->TxStarted );

	Controller_Send( base, length );
}

// --
