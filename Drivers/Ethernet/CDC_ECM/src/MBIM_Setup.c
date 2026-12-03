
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
	char ip_type[12];
	LONG length;
	LONG index;
	LONG error;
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

	unit->unit_MBIMIPType = MBIM_IPV4;

	length = IDOS->GetVar( USB2_ENV( MBIM_IP_TYPE_VAR ), ip_type, sizeof( ip_type ), GVF_GLOBAL_ONLY | GVF_BINARY_VAR );

	if ( length >= 0 )
	{
		if ( ( (U32) length >= sizeof( ip_type ) ) || ( ! length ) || ( memchr( ip_type, 0, length ) ) )
		{
			return ( FALSE );
		}

		ip_type[length] = 0;

		if ( ! strcmp( ip_type, "IPv6" ) )
		{
			unit->unit_MBIMIPType = MBIM_IPV6;
		}
		else if ( ! strcmp( ip_type, "IPv4v6" ) )
		{
			unit->unit_MBIMIPType = MBIM_IPV4V6;
		}
		else if ( strcmp( ip_type, "IPv4" ) )
		{
			IExec->DebugPrintF( "USB2 MBIM: IP type must be IPv4, IPv6 or IPv4v6\n" );

			return ( FALSE );
		}
	}
	else
	{
		error = IDOS->IoErr();

		if ( ( error != ERROR_OBJECT_NOT_FOUND ) && ( error != ERROR_DIR_NOT_FOUND ) )
		{
			IExec->DebugPrintF( "USB2 MBIM: could not read the IP type (DOS error %ld)\n", error );

			return ( FALSE );
		}
	}

	if ( unit->unit_MBIMPreferredMTU >= ( ( unit->unit_MBIMIPType & MBIM_IPV6 ) ? MBIM_IPV6_MIN_MTU : 68 ) )
	{
		unit->unit_MBIMMTU = MIN( unit->unit_MBIMMTU, unit->unit_MBIMPreferredMTU );
	}

	if ( ( unit->unit_MBIMIPType & MBIM_IPV6 ) && ( unit->unit_MBIMMTU < MBIM_IPV6_MIN_MTU ) )
	{
		return ( FALSE );
	}

	unit->unit_MBIMControlSize = MIN( unit->unit_MBIMControlSize, MBIM_CONTROL_MAX );
	unit->unit_MBIMMTU = MIN( unit->unit_MBIMMTU, ETHERNET_PAYLOAD_MTU );
	unit->unit_MBIMMaxMTU = unit->unit_MBIMMTU;

	return ( TRUE );
}

// --

static S32
Attach( struct devUnit *unit, U32 timeout )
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

	length = MBIM_BasicCommand( unit, MBIM_CID_PACKET_SERVICE, TRUE, attach, sizeof( attach ), timeout );

	return ( ( length >= 8 ) && ( CDC_Get32( info + 4 ) == MBIM_ATTACHED ) );
}

// --

U32
MBIM_FormatConnect( U8 *request, U32 session, U32 ip_type, S32 activate, const char *apn )
{
	U32 length;
	U32 bytes;
	U32 index;
	S32 ok;

	bytes = MBIM_CONNECT_HEADER;

	memset( request, 0, MBIM_CONNECT_INFO_MAX );

	CDC_Put32( request, session );

	CDC_Put32( request + 4, activate );

	CDC_Put32( request + 40, ip_type );

	memcpy( request + 44, InternetContext, sizeof( InternetContext ) );

	if ( activate )
	{
		length = strlen( apn );

		CDC_Put32( request + 8, bytes );

		CDC_Put32( request + 12, length * 2 );

		for( index = 0; index < length; index++ )
		{
			request[bytes + index * 2] = apn[index];
		}

		bytes += ( length * 2 + 3 ) & ~3U;
		ok = MBIM_EncodeCredentials( request, MBIM_CONNECT_INFO_MAX, &bytes );

		if ( ! ok )
		{
			MBIM_ClearSecret( request, MBIM_CONNECT_INFO_MAX );

			IExec->DebugPrintF( "USB2 MBIM: invalid carrier authentication settings\n" );

			return ( FALSE );
		}
	}

	return ( bytes );
}

// --

U32
MBIM_BuildConnect( struct devUnit *unit, S32 activate, U8 *request )
{
	return ( MBIM_FormatConnect( request, 0, unit->unit_MBIMIPType, activate, unit->unit_MBIMAPN ) );
}

// --

static S32
Connect( struct devUnit *unit, S32 activate, U32 timeout )
{
	U8 request[MBIM_CONNECT_INFO_MAX];
	const U8 *info;
	U32 bytes;
	U32 length;

	bytes = MBIM_BuildConnect( unit, activate, request );

	if ( ! bytes )
	{
		return ( FALSE );
	}

	if ( activate )
	{
		unit->unit_MBIMActivationSent = TRUE;
	}

	info = unit->unit_MBIMReply + MBIM_COMMAND_HEADER;

	length = MBIM_BasicCommand( unit, MBIM_CID_CONNECT, TRUE, request, bytes, timeout );

	if ( activate )
	{
		MBIM_ClearSecret( request, bytes );
	}

	return ( ( length >= 36 ) && ( ! CDC_Get32( info ) ) &&
		( CDC_Get32( info + 4 ) == ( activate ? MBIM_ACTIVATED : MBIM_DEACTIVATED ) ) );
}

// --

S32
MBIM_ActivateSession( struct devUnit *unit, U32 timeout )
{
	if ( unit->unit_MBIMActivationSent )
	{
		// A previous activation may have succeeded before its response was lost.
		if ( Connect( unit, FALSE, MBIM_TIMEOUT ) )
		{
			unit->unit_MBIMActivationSent = FALSE;
		}
	}

	unit->unit_ECMLink = ( Attach( unit, timeout ) ) && ( Connect( unit, TRUE, timeout ) );

	if ( ( ! unit->unit_ECMLink ) || ( ! MBIM_ReadIPConfig( unit ) ) || ( ! unit->unit_ECMLink ) )
	{
		unit->unit_ECMLink = FALSE;

		if ( ( unit->unit_MBIMActivationSent ) && ( Connect( unit, FALSE, MBIM_TIMEOUT ) ) )
		{
			unit->unit_MBIMActivationSent = FALSE;
		}

		IExec->DebugPrintF( "USB2 MBIM: could not activate session 0 and obtain the selected IP configuration\n" );

		return ( FALSE );
	}

	unit->unit_MBIMConfigChanged = TRUE;

	return ( TRUE );
}

// --

S32
MBIM_Setup( struct devUnit *unit )
{
	U8 request[16];
	U32 length;

	if ( ! MBIM_OpenTransport( unit ) )
	{
		return ( FALSE );
	}

	CDC_Put32( request + 12, unit->unit_MBIMControlSize );

	length = MBIM_Exchange( unit, MBIM_OPEN, request, sizeof( request ), MBIM_TIMEOUT );

	if ( ( length < 16 ) || ( CDC_Get32( unit->unit_MBIMReply + 12 ) ) )
	{
		if ( length == 16 )
		{
			unit->unit_MBIMOpenSent = FALSE;
		}

		IExec->DebugPrintF( "USB2 MBIM: could not open the modem control channel\n" );

		return ( FALSE );
	}

	unit->unit_MBIMOpened = TRUE;

	return ( ( MBIM_ActivateSession( unit, MBIM_NETWORK_TIMEOUT ) ) && ( Wired_LocalMAC( unit ) ) );
}

// --

void
MBIM_Close( struct devUnit *unit )
{
	U8 request[12];

	MBIM_CancelRecovery( unit );

	MBIM_FreeStreams( unit );

	MBIM_Unpublish( unit );

	if ( unit->unit_MBIMOpenSent )
	{
		if ( unit->unit_MBIMActivationSent )
		{
			Connect( unit, FALSE, MBIM_TIMEOUT );
		}

		MBIM_Exchange( unit, MBIM_CLOSE, request, sizeof( request ), MBIM_TIMEOUT );
	}

	MBIM_CloseTransport( unit );

	unit->unit_MBIMOpened = FALSE;
	unit->unit_MBIMOpenSent = FALSE;
	unit->unit_MBIMActivationSent = FALSE;
}

// --
