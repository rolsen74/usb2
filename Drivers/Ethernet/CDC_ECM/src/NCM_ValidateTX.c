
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
ValidateIPv4Checksum( struct devUnit *unit, const U8 *ip, U32 length )
{
	U32 header;
	U32 total;
	U8 capability;

	if ( ( length < 20 ) || ( ( ip[0] >> 4 ) != 4 ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	header = ( ip[0] & 15 ) * 4;
	capability = ( header == 20 ) ? NCM_TX_CAP_IP4_BASIC : NCM_TX_CAP_IP4_OPTIONS;

	total = NCM_GetNetwork16( ip + 2 );

	if ( ( header < 20 ) || ( total < header ) || ( total > length ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	return ( ( unit->unit_NCMTxChecksum & capability ) ? S2ERR_NO_ERROR : S2ERR_NOT_SUPPORTED );
}

// --

static S32
PrepareTransportChecksum( struct devUnit *unit, U8 *frame, U32 length, U32 l2, U32 mss )
{
	const U8 *addresses;
	U8 *ip;
	U8 *transport;
	U32 ip_size;
	U32 l3;
	U32 l4;
	U32 address_size;
	U32 payload;
	U32 checksum;
	U32 offset;
	U32 datagram_size;
	U16 type;
	U8 protocol;
	U8 capability;
	U8 segmentation;

	ip = frame + l2;
	ip_size = length - l2;

	type = NCM_GetNetwork16( frame + l2 - 2 );

	if ( type == NCM_ETHERTYPE_IPV4 )
	{
		l3 = 20;

		if ( ( ip_size < l3 ) || ( ip[0] != 0x45 ) || ( NCM_GetNetwork16( ip + 6 ) & 0xbfff ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		payload = NCM_GetNetwork16( ip + 2 );

		if ( ( payload < l3 ) || ( payload > ip_size ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		payload -= l3;
		protocol = ip[9];
		addresses = ip + 12;
		address_size = 8;
	}
	else if ( type == NCM_ETHERTYPE_IPV6 )
	{
		l3 = 40;

		if ( ( ip_size < l3 ) || ( ( ip[0] >> 4 ) != 6 ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		payload = NCM_GetNetwork16( ip + 4 );

		if ( payload > ip_size - l3 )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		protocol = ip[6];
		addresses = ip + 8;
		address_size = 32;
	}
	else
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	transport = ip + l3;

	if ( protocol == NCM_IPPROTO_TCP )
	{
		if ( payload < 20 )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		l4 = ( transport[12] >> 4 ) * 4;

		// SYN, RST, URG and CWR require special segmentation handling.
		if ( ( l4 < 20 ) || ( l4 > payload ) || ( ( mss ) && ( transport[13] & 0xa6 ) ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		offset = 16;
		capability = NCM_TX_CAP_TCP;
		segmentation = ( type == NCM_ETHERTYPE_IPV4 ) ? USB2_NCM_SEGMENT_TCP4 : USB2_NCM_SEGMENT_TCP6;
	}
	else if ( protocol == NCM_IPPROTO_UDP )
	{
		l4 = 8;

		if ( ( payload < l4 ) || ( NCM_GetNetwork16( transport + 4 ) != payload ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		offset = 6;
		capability = NCM_TX_CAP_UDP;
		segmentation = ( type == NCM_ETHERTYPE_IPV4 ) ? USB2_NCM_SEGMENT_UDP4 : USB2_NCM_SEGMENT_UDP6;
	}
	else
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	if ( mss )
	{
		if ( ! ( unit->unit_NCMTxLSO & segmentation ) )
		{
			return ( S2ERR_NOT_SUPPORTED );
		}

		if ( ( payload != ip_size - l3 ) || ( mss >= payload - l4 ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		datagram_size = length;

		if ( NCM_InsertTxVLAN( unit, frame, USB2_ETH_CMD_NCM_TX_SEGMENT ) )
		{
			datagram_size -= NCM_VLAN_SIZE;
		}

		if ( ( datagram_size > unit->unit_NCMTxLSOMax ) || ( mss > ETHERNET_MTU - l2 - l3 - l4 ) )
		{
			return ( S2ERR_MTU_EXCEEDED );
		}
	}
	else if ( ! ( unit->unit_NCMTxChecksum & capability ) )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	// Seed the field with the uncomplemented pseudo-header sum.
	checksum = protocol + payload;

	while( address_size )
	{
		checksum += NCM_GetNetwork16( addresses );

		addresses += 2;
		address_size -= 2;
	}

	checksum = ( checksum & 0xffff ) + ( checksum >> 16 );
	checksum = ( checksum & 0xffff ) + ( checksum >> 16 );
	transport[offset] = checksum >> 8;
	transport[offset + 1] = checksum;

	return ( S2ERR_NO_ERROR );
}

// --

S32
NCM_ValidateTX( struct devUnit *unit, struct IOSana2Req *request, U8 *frame, U32 length )
{
	U32 header;
	U32 mss;
	U16 command;
	U16 type;
	S32 error;

	if ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM )
	{
		return ( TRUE );
	}

	command = request->ios2_Req.io_Command;
	error = S2ERR_NO_ERROR;

	header = NCM_TxEthernetHeader( frame, length );

	if ( ! header )
	{
		error = S2ERR_BAD_ARGUMENT;
	}
	else if ( command == USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM )
	{
		type = NCM_GetNetwork16( frame + header - 2 );

		error = ( type == NCM_ETHERTYPE_IPV4 ) ?
			ValidateIPv4Checksum( unit, frame + header, length - header ) : S2ERR_BAD_ARGUMENT;
	}
	else if ( NCM_TX_TRANSPORT_COMMAND( command ) )
	{
		mss = ( command == USB2_ETH_CMD_NCM_TX_SEGMENT ) ? request->ios2_PacketType : 0;

		if ( ( command == USB2_ETH_CMD_NCM_TX_SEGMENT ) && ( ! mss ) )
		{
			error = S2ERR_BAD_ARGUMENT;
		}
		else
		{
			error = PrepareTransportChecksum( unit, frame, length, header, mss );
		}
	}

	if ( error )
	{
		request->ios2_Req.io_Error = error;
		request->ios2_WireError = S2WERR_GENERIC_ERROR;
	}

	return ( ! error );
}

// --
