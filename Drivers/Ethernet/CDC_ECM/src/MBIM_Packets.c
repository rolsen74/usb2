
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static const U8 ModemAddress[6] = { 0x02, 0x4d, 0x42, 0x49, 0x4d, 0x01 };

// --

static U32
IPv4Length( const U8 *data, U32 size )
{
	U32 length;
	U32 header;

	if ( ( size < 20 ) || ( ( data[0] >> 4 ) != 4 ) )
	{
		return ( 0 );
	}

	header = ( data[0] & 0x0f ) * 4;
	length = ( (U32) data[2] << 8 ) | data[3];

	return ( ( header >= 20 && length >= header && length <= size ) ? length : 0 );
}

// --

void
MBIM_Receive( struct devUnit *unit, const U8 *data, U32 length )
{
	U8 frame[ETHERNET_MTU];

	if ( ( ! length ) || ( length > unit->unit_MBIMMTU ) || ( IPv4Length( data, length ) != length ) )
	{
		return;
	}

	memcpy( frame, unit->unit_CurrentAddress, 6 );

	memcpy( frame + 6, ModemAddress, 6 );

	frame[12] = 0x08;
	frame[13] = 0;

	memcpy( frame + 14, data, length );

	ReadPacket( unit, frame, length + 14 );
}

// --

static void
ReplyARP( struct devUnit *unit, const U8 *frame, U32 length )
{
	static const U8 request[8] = { 0, 1, 8, 0, 6, 4, 0, 1 };

	U8 reply[42];

	// The modem carries IP only. Resolve the gateway and on-link IPv4 peers locally.
	if ( ( length < sizeof( reply ) ) || ( memcmp( frame + 14, request, sizeof( request ) ) ) ||
		( memcmp( frame + 28, unit->unit_MBIMAddress, 4 ) ) || ( ! frame[38] ) || ( frame[38] >= 224 ) ||
		( ! memcmp( frame + 38, unit->unit_MBIMAddress, 4 ) ) )
	{
		return;
	}

	memcpy( reply, frame + 22, 6 );

	memcpy( reply + 6, ModemAddress, 6 );

	reply[12] = 0x08;
	reply[13] = 0x06;

	memcpy( reply + 14, request, sizeof( request ) );

	reply[21] = 2;

	memcpy( reply + 22, ModemAddress, 6 );

	memcpy( reply + 28, frame + 38, 4 );

	memcpy( reply + 32, frame + 22, 10 );

	ReadPacket( unit, reply, sizeof( reply ) );
}

// --

S32
ECM_LocalTX( struct devUnit *unit, struct IOSana2Req *request, const U8 *frame, U32 length )
{
	U32 type;
	U32 ip_length;

	if ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM )
	{
		return ( FALSE );
	}

	type = ( (U32) frame[12] << 8 ) | frame[13];

	if ( type == 0x0806 )
	{
		ReplyARP( unit, frame, length );

		request->ios2_WireError = 0;

		return ( TRUE );
	}

	if ( type == 0x0800 )
	{
		ip_length = IPv4Length( frame + 14, length - 14 );

		if ( ( ip_length ) && ( ip_length <= unit->unit_MBIMMTU ) )
		{
			return ( FALSE );
		}

		request->ios2_Req.io_Error = ip_length ? S2ERR_MTU_EXCEEDED : S2ERR_BAD_ARGUMENT;
	}
	else
	{
		request->ios2_Req.io_Error = S2ERR_NOT_SUPPORTED;
	}

	request->ios2_WireError = S2WERR_GENERIC_ERROR;

	return ( TRUE );
}

// --
