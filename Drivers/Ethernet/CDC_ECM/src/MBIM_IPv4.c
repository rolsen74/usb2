
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

// --

#include <devices/usb2env.h>
#include <stdio.h>

// --

static S32
ValidRange( U32 offset, U32 bytes, U32 length )
{
	return ( ( offset >= MBIM_IP_INFO_SIZE ) && ( offset <= length ) && ( bytes <= length - offset ) );
}

// --

S32
MBIM_ReadIPv4( struct devUnit *unit )
{
	static const U8 fallback_gateway[4] = { 169, 254, 0, 1 };

	const U8 *data;
	U8 request[MBIM_IP_INFO_SIZE];
	U32 offset;
	U32 count;
	U32 length;
	U32 flags;
	U32 mtu;

	memset( request, 0, sizeof( request ) );

	length = MBIM_BasicCommand( unit, MBIM_CID_IP_CONFIGURATION, FALSE, request, sizeof( request ), MBIM_TIMEOUT );
	data = unit->unit_MBIMReply + 48;

	if ( ( length < MBIM_IP_INFO_SIZE ) || ( CDC_Get32( data ) ) )
	{
		return ( FALSE );
	}

	flags = CDC_Get32( data + 4 );
	count = CDC_Get32( data + 12 );
	offset = CDC_Get32( data + 16 );

	if ( ( ! ( flags & 1 ) ) || ( ! count ) || ( count > length / 8 ) ||
		( ! ValidRange( offset, count * 8, length ) ) || ( CDC_Get32( data + offset ) > 32 ) ||
		( ! data[offset + 4] ) || ( data[offset + 4] >= 224 ) )
	{
		return ( FALSE );
	}

	unit->unit_MBIMPrefix = CDC_Get32( data + offset );

	memcpy( unit->unit_MBIMAddress, data + offset + 4, 4 );

	offset = CDC_Get32( data + 28 );

	if ( ( flags & 2 ) && ( ValidRange( offset, 4, length ) ) && ( CDC_Get32( data + offset ) ) )
	{
		memcpy( unit->unit_MBIMGateway, data + offset, 4 );
	}
	else
	{
		memcpy( unit->unit_MBIMGateway, fallback_gateway, 4 );

		if ( ! memcmp( unit->unit_MBIMAddress, unit->unit_MBIMGateway, 4 ) )
		{
			unit->unit_MBIMGateway[3] = 2;
		}
	}

	memset( unit->unit_MBIMDNS, 0, sizeof( unit->unit_MBIMDNS ) );

	offset = CDC_Get32( data + 40 );
	count = MIN( CDC_Get32( data + 36 ), 2 );

	if ( ( flags & 4 ) && ( count ) && ( ValidRange( offset, count * 4, length ) ) )
	{
		memcpy( unit->unit_MBIMDNS, data + offset, count * 4 );
	}

	mtu = CDC_Get32( data + 52 );
	unit->unit_MBIMMTU = unit->unit_MBIMMaxMTU;

	if ( ( flags & 8 ) && ( mtu >= 68 ) && ( mtu < unit->unit_MBIMMTU ) )
	{
		unit->unit_MBIMMTU = mtu;
	}

	return ( TRUE );
}

// --

static void
ConfigName( struct devUnit *unit, char *name, U32 size )
{
	snprintf( name, size, USB2_ENV( "USB2-MBIM-Unit-%lu" ), (unsigned long) unit->unit_UnitNumber );
}

// --

void
MBIM_Publish( struct devUnit *unit )
{
	char name[32];
	char info[256];

	if ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM )
	{
		return;
	}

	ConfigName( unit, name, sizeof( name ) );

	snprintf( info, sizeof( info ),
		"Device usb2ethernet.device unit %lu\nIPv4 %u.%u.%u.%u/%lu\nGateway %u.%u.%u.%u\n"
		"DNS %u.%u.%u.%u %u.%u.%u.%u\nMTU %u\n",
		(unsigned long) unit->unit_UnitNumber,
		unit->unit_MBIMAddress[0], unit->unit_MBIMAddress[1], unit->unit_MBIMAddress[2], unit->unit_MBIMAddress[3],
		(unsigned long) unit->unit_MBIMPrefix,
		unit->unit_MBIMGateway[0], unit->unit_MBIMGateway[1], unit->unit_MBIMGateway[2], unit->unit_MBIMGateway[3],
		unit->unit_MBIMDNS[0][0], unit->unit_MBIMDNS[0][1], unit->unit_MBIMDNS[0][2], unit->unit_MBIMDNS[0][3],
		unit->unit_MBIMDNS[1][0], unit->unit_MBIMDNS[1][1], unit->unit_MBIMDNS[1][2], unit->unit_MBIMDNS[1][3],
		unit->unit_MBIMMTU );

	unit->unit_MBIMPublished = USB2_SetEnv( IDOS, name, info, strlen( info ), GVF_GLOBAL_ONLY ) != 0;

	IExec->DebugPrintF( "USB2 MBIM: %s", info );
}

// --

void
MBIM_Unpublish( struct devUnit *unit )
{
	char name[32];

	if ( unit->unit_MBIMPublished )
	{
		ConfigName( unit, name, sizeof( name ) );

		IDOS->DeleteVar( name, GVF_GLOBAL_ONLY );

		unit->unit_MBIMPublished = FALSE;
	}
}

// --
