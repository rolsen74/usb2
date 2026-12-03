
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_TX_APPEND_FCS 0x0001
#define NCM_TX_IP4_CHECKSUM 0x0002
#define NCM_TX_TRANSPORT_CHECKSUM 0x0004
#define NCM_TX_INSERT_VLAN 0x0008
#define NCM_TX_SEGMENT 0x0010
#define NCM_TX_FLAG_TCP 0x02
#define NCM_TX_FLAG_UDP 0x03
#define NCM_TX_FLAG_IP4 0x08
#define NCM_TX_FLAG_IP6 0x0c
#define NCM_TX_FLAG_IP_MASK 0x0c

// --

static U32
WriteChecksum( U8 *ndp, U8 *ip, U32 l2, U32 length, U16 command )
{
	U8 *transport;
	U32 l3;
	U8 protocol;
	U8 flags;
	U8 l4;

	// The copied frame has passed NCM_ValidateTX.
	if ( ( ip[0] >> 4 ) == 4 )
	{
		l3 = ( ip[0] & 15 ) * 4;
		flags = NCM_TX_FLAG_IP4;
		protocol = ip[9];

		if ( ( command == USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM ) || ( command == USB2_ETH_CMD_NCM_TX_SEGMENT ) )
		{
			ip[10] = 0;
			ip[11] = 0;
		}

		if ( NCM_TX_TRANSPORT_COMMAND( command ) )
		{
			length = l2 + NCM_GetNetwork16( ip + 2 );
		}
	}
	else
	{
		l3 = 40;
		flags = NCM_TX_FLAG_IP6;
		protocol = ip[6];
		length = l2 + l3 + NCM_GetNetwork16( ip + 4 );
	}

	if ( NCM_TX_TRANSPORT_COMMAND( command ) )
	{
		transport = ip + l3;

		if ( protocol == NCM_IPPROTO_TCP )
		{
			l4 = ( transport[12] >> 4 ) * 4;
			flags |= NCM_TX_FLAG_TCP;
		}
		else
		{
			l4 = 8;
			flags |= NCM_TX_FLAG_UDP;
		}

		ndp[24] = l4;
	}

	ndp[15] = flags;
	ndp[22] = l3;
	ndp[25] = l2;

	return ( length );
}

// --

U32
NCM_WriteExtendedDatagram( struct devUnit *unit, U8 *ndp, U8 *frame, U32 length, U16 command, U16 mss )
{
	U32 padded;
	U32 crc;
	U32 l2;
	U16 tag;
	U16 requests;

	requests = 0;

	if ( ( unit->unit_NCMTxFCS ) || ( NCM_TX_CHECKSUM_COMMAND( command ) ) )
	{
		requests = NCM_TX_APPEND_FCS;
	}

	if ( NCM_InsertTxVLAN( unit, frame, command ) )
	{
		tag = NCM_GetNetwork16( frame + 14 );

		requests |= NCM_TX_INSERT_VLAN;

		CDC_Put16( ndp + 20, tag );

		memmove( frame + 12, frame + 16, length - 16 );

		length -= NCM_VLAN_SIZE;
	}

	if ( NCM_TX_CHECKSUM_COMMAND( command ) )
	{
		l2 = NCM_TxEthernetHeader( frame, length );

		length = WriteChecksum( ndp, frame + l2, l2, length, command );

		requests |= ( command == USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM ) ?
			NCM_TX_IP4_CHECKSUM : NCM_TX_TRANSPORT_CHECKSUM;
	}

	if ( mss )
	{
		requests |= NCM_TX_SEGMENT;

		if ( ( ndp[15] & NCM_TX_FLAG_IP_MASK ) == NCM_TX_FLAG_IP4 )
		{
			requests |= NCM_TX_IP4_CHECKSUM;
		}

		CDC_Put16( ndp + 18, mss );

		// The adapter pads each segment. NDPX describes the full datagram.
		padded = length;
	}
	else
	{
		padded = MAX( length, ( requests & NCM_TX_INSERT_VLAN ) ? 60 - NCM_VLAN_SIZE : 60 );
	}

	memset( frame + length, 0, padded - length );

	if ( ! requests )
	{
		crc = CDC_EthernetCRC( frame, padded );

		CDC_Put32( frame + padded, crc );

		padded += 4;
	}

	memcpy( ndp, "ncxt", 4 );

	CDC_Put32( ndp + 8, frame - ndp );

	CDC_Put32( ndp + 12, padded | ( (U32) ndp[15] << 24 ) );

	CDC_Put16( ndp + 16, requests );

	return ( padded );
}

// --

U32
NCM_FrameExtendedTX( struct devUnit *unit, U8 *buffer, U32 length, U16 command, U16 mss )
{
	U32 start;
	U32 header;
	U32 frame;
	U32 padded;
	U32 block;

	start = unit->unit_NCMNDP + NCM_NDPX_SIZE + 1;

	header = NCM_TxEthernetHeader( buffer, length );

	if ( NCM_InsertTxVLAN( unit, buffer, command ) )
	{
		header -= NCM_VLAN_SIZE;
	}

	frame = NCM_FrameOffset( unit->unit_NCMTxDivisor, unit->unit_NCMTxRemainder, start, header );

	memmove( buffer + frame, buffer, length );

	memset( buffer, 0, frame );

	padded = NCM_WriteExtendedDatagram( unit, buffer + unit->unit_NCMNDP, buffer + frame, length, command, mss );

	block = frame + padded;

	memcpy( buffer, "ncmx", 4 );

	CDC_Put16( buffer + 4, NCM_NTHX_SIZE );

	CDC_Put16( buffer + 6, unit->unit_NCMSequence++ );

	CDC_Put32( buffer + 8, block );

	CDC_Put32( buffer + 12, unit->unit_NCMNDP );

	return ( block );
}

// --

U32
NCM_FrameRequestTX( struct devUnit *unit, struct IOSana2Req *request, U8 *buffer, U32 length )
{
	U16 command;
	U16 mss;

	command = request->ios2_Req.io_Command;

	if ( NCM_TX_CHECKSUM_COMMAND( command ) )
	{
		mss = ( command == USB2_ETH_CMD_NCM_TX_SEGMENT ) ? request->ios2_PacketType : 0;

		return ( NCM_FrameExtendedTX( unit, buffer, length, command, mss ) );
	}

	return ( Wired_FrameTX( unit, buffer, length ) );
}

// --
