
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

#include <devices/usb2env.h>

// --

static const U8 InternetContext[16] =
{
	0x7e, 0x5e, 0x2a, 0x7e, 0x4e, 0x6f, 0x72, 0x72, 0x73, 0x6b, 0x65, 0x6e, 0x7e, 0x5e, 0x2a, 0x7e
};

// --

S32
MBIM_Prepare( struct devUnit *unit )
{
	LONG length;
	LONG index;
	char c;

	if ( ( unit->unit_MBIMControlSize < MBIM_CONTROL_MIN ) || ( unit->unit_MBIMMTU < 68 ) )
	{
		return ( FALSE );
	}

	length = USB2_GetRenamedEnv( IDOS, USB2_ENV( MBIM_APN_VAR ), USB2_ENV( MBIM_APN_OLD_VAR ),
		unit->unit_MBIMAPN, sizeof( unit->unit_MBIMAPN ), GVF_GLOBAL_ONLY );

	if ( ( length <= 0 ) || ( (U32) length >= sizeof( unit->unit_MBIMAPN ) ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < length; index++ )
	{
		c = unit->unit_MBIMAPN[index];

		if ( ! ( ( ( c >= 'a' ) && ( c <= 'z' ) ) || ( ( c >= 'A' ) && ( c <= 'Z' ) ) ||
			( ( c >= '0' ) && ( c <= '9' ) ) || ( c == '.' ) || ( c == '-' ) ) )
		{
			return ( FALSE );
		}
	}

	unit->unit_MBIMAPN[length] = 0;
	unit->unit_MBIMControlSize = MIN( unit->unit_MBIMControlSize, MBIM_CONTROL_MAX );
	unit->unit_MBIMMTU = MIN( unit->unit_MBIMMTU, ETHERNET_PAYLOAD_MTU );
	unit->unit_MBIMMaxMTU = unit->unit_MBIMMTU;

	return ( TRUE );
}

// --

static S32
Attach( struct devUnit *unit )
{
	const U8 *info;
	U8 attach[4];
	U32 length;

	info = unit->unit_MBIMReply + 48;

	length = MBIM_BasicCommand( unit, MBIM_CID_PACKET_SERVICE, FALSE, NULL, 0, MBIM_TIMEOUT );

	if ( ( length >= 8 ) && ( CDC_Get32( info + 4 ) == MBIM_ATTACHED ) )
	{
		return ( TRUE );
	}

	memset( attach, 0, sizeof( attach ) );

	length = MBIM_BasicCommand( unit, MBIM_CID_PACKET_SERVICE, TRUE, attach, sizeof( attach ), MBIM_NETWORK_TIMEOUT );

	return ( ( length >= 8 ) && ( CDC_Get32( info + 4 ) == MBIM_ATTACHED ) );
}

// --

static S32
Connect( struct devUnit *unit, S32 activate )
{
	U8 request[MBIM_CONNECT_INFO_MAX];
	const U8 *info;
	U32 length;
	U32 bytes;
	U32 index;

	bytes = 60;
	info = unit->unit_MBIMReply + 48;

	memset( request, 0, sizeof( request ) );

	CDC_Put32( request + 4, activate );

	CDC_Put32( request + 40, MBIM_IPV4 );

	memcpy( request + 44, InternetContext, sizeof( InternetContext ) );

	if ( activate )
	{
		length = strlen( unit->unit_MBIMAPN );

		CDC_Put32( request + 8, bytes );

		CDC_Put32( request + 12, length * 2 );

		for( index = 0; index < length; index++ )
		{
			request[bytes + index * 2] = unit->unit_MBIMAPN[index];
		}

		bytes += ( length * 2 + 3 ) & ~3U;
		unit->unit_MBIMActivationSent = TRUE;
	}

	length = MBIM_BasicCommand( unit, MBIM_CID_CONNECT, TRUE, request, bytes,
		activate ? MBIM_NETWORK_TIMEOUT : MBIM_TIMEOUT );

	return ( ( length >= 36 ) && ( ! CDC_Get32( info ) ) &&
		( CDC_Get32( info + 4 ) == ( activate ? MBIM_ACTIVATED : MBIM_DEACTIVATED ) ) );
}

// --

S32
MBIM_ActivateIPv4( struct devUnit *unit )
{
	if ( unit->unit_MBIMActivationSent )
	{
		// A previous activation may have succeeded before its response was lost.
		if ( Connect( unit, FALSE ) )
		{
			unit->unit_MBIMActivationSent = FALSE;
		}
	}

	if ( ( ! Attach( unit ) ) || ( ! Connect( unit, TRUE ) ) || ( ! MBIM_ReadIPv4( unit ) ) )
	{
		if ( ( unit->unit_MBIMActivationSent ) && ( Connect( unit, FALSE ) ) )
		{
			unit->unit_MBIMActivationSent = FALSE;
		}

		IExec->DebugPrintF( "USB2 MBIM: could not activate the IPv4 session and obtain its configuration\n" );

		return ( FALSE );
	}

	unit->unit_ECMLink = TRUE;

	return ( TRUE );
}

// --

S32
MBIM_Setup( struct devUnit *unit )
{
	U8 request[16];
	U32 length;

	unit->unit_MBIMReply = IExec->AllocVecTags( unit->unit_MBIMControlSize, TAG_END );

	if ( ! unit->unit_MBIMReply )
	{
		return ( FALSE );
	}

	CDC_Put32( request + 12, unit->unit_MBIMControlSize );

	length = MBIM_Exchange( unit, MBIM_OPEN, request, sizeof( request ), MBIM_TIMEOUT );

	if ( ( length < 16 ) || ( CDC_Get32( unit->unit_MBIMReply + 12 ) ) )
	{
		IExec->DebugPrintF( "USB2 MBIM: could not open the modem control channel\n" );

		return ( FALSE );
	}

	unit->unit_MBIMOpened = TRUE;

	return ( ( MBIM_ActivateIPv4( unit ) ) && ( Wired_LocalMAC( unit ) ) );
}

// --

void
MBIM_Close( struct devUnit *unit )
{
	U8 request[12];

	if ( unit->unit_MBIMOpened )
	{
		if ( unit->unit_MBIMActivationSent )
		{
			Connect( unit, FALSE );
		}

		MBIM_Exchange( unit, MBIM_CLOSE, request, sizeof( request ), MBIM_TIMEOUT );
	}

	IExec->FreeVec( unit->unit_MBIMReply );

	unit->unit_MBIMReply = NULL;
	unit->unit_MBIMOpened = FALSE;
	unit->unit_MBIMActivationSent = FALSE;
}

// --
