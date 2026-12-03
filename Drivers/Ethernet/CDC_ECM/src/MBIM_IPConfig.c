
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

S32
MBIM_ConfigRange( U32 offset, U32 bytes, U32 length )
{
	return ( ( offset >= MBIM_IP_INFO_SIZE ) && ( ! ( offset & 3 ) ) &&
		( offset <= length ) && ( bytes <= length - offset ) );
}

// --

S32
MBIM_ApplyIPConfig( struct devUnit *unit, const U8 *data, U32 length )
{
	struct MBIMIPConfig config;

	if ( ( length < MBIM_IP_INFO_SIZE ) || ( CDC_Get32( data ) ) )
	{
		return ( FALSE );
	}

	memset( &config, 0, sizeof( config ) );

	config.MTU = unit->unit_MBIMMaxMTU;

	if ( ( unit->unit_MBIMIPType & MBIM_IPV4 ) && ( ! MBIM_DecodeIPv4( &config, data, length ) ) )
	{
		return ( FALSE );
	}

	if ( ( unit->unit_MBIMIPType & MBIM_IPV6 ) && ( ! MBIM_DecodeIPv6( &config, data, length ) ) )
	{
		return ( FALSE );
	}

	if ( memcmp( &unit->unit_MBIMIPConfig, &config, sizeof( config ) ) )
	{
		unit->unit_MBIMIPConfig = config;
		unit->unit_MBIMMTU = config.MTU;
		unit->unit_MBIMConfigChanged = TRUE;
	}

	return ( TRUE );
}

// --

S32
MBIM_ReadIPConfig( struct devUnit *unit )
{
	U8 request[MBIM_IP_INFO_SIZE];
	U32 length;

	memset( request, 0, sizeof( request ) );

	length = MBIM_BasicCommand( unit, MBIM_CID_IP_CONFIGURATION, FALSE, request, sizeof( request ), MBIM_TIMEOUT );

	return ( MBIM_ApplyIPConfig( unit, unit->unit_MBIMReply + MBIM_COMMAND_HEADER, length ) );
}

// --

static S32
ValidIPv6DNS( const U8 *address )
{
	static const U8 zero[16];

	return ( memcmp( address, zero, sizeof( zero ) ) != 0 );
}

// --

static U32
AppendIPv6( char *info, U32 size, U32 used, const char *label, const U8 *address, S32 prefix )
{
	char suffix[8];
	U32 index;
	U32 value;

	suffix[0] = 0;

	if ( ( prefix >= 0 ) && ( prefix <= 128 ) )
	{
		snprintf( suffix, sizeof( suffix ), "/%u", (unsigned) prefix );
	}

	used += snprintf( info + used, size - used, "%s ", label );

	for( index = 0; index < 16; index += 2 )
	{
		value = ( (U32) address[index] << 8 ) | address[index + 1];

		used += snprintf( info + used, size - used, "%s%x", index ? ":" : "", (unsigned) value );
	}

	return ( used + snprintf( info + used, size - used, "%s\n", suffix ) );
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
	char info[512];
	U32 used;

	if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM ) || ( ! unit->unit_ECMLink ) )
	{
		return;
	}

	ConfigName( unit, name, sizeof( name ) );

	used = snprintf( info, sizeof( info ), "Device usb2ethernet.device unit %lu\n",
		(unsigned long) unit->unit_UnitNumber );

	if ( unit->unit_MBIMIPType & MBIM_IPV4 )
	{
		used += snprintf( info + used, sizeof( info ) - used,
			"IPv4 %u.%u.%u.%u/%lu\nGateway %u.%u.%u.%u\nDNS %u.%u.%u.%u %u.%u.%u.%u\n",
		unit->unit_MBIMIPConfig.IPv4Address[0], unit->unit_MBIMIPConfig.IPv4Address[1], unit->unit_MBIMIPConfig.IPv4Address[2], unit->unit_MBIMIPConfig.IPv4Address[3],
		(unsigned long) unit->unit_MBIMIPConfig.IPv4Prefix,
		unit->unit_MBIMIPConfig.IPv4Gateway[0], unit->unit_MBIMIPConfig.IPv4Gateway[1], unit->unit_MBIMIPConfig.IPv4Gateway[2], unit->unit_MBIMIPConfig.IPv4Gateway[3],
		unit->unit_MBIMIPConfig.IPv4DNS[0][0], unit->unit_MBIMIPConfig.IPv4DNS[0][1], unit->unit_MBIMIPConfig.IPv4DNS[0][2], unit->unit_MBIMIPConfig.IPv4DNS[0][3],
		unit->unit_MBIMIPConfig.IPv4DNS[1][0], unit->unit_MBIMIPConfig.IPv4DNS[1][1], unit->unit_MBIMIPConfig.IPv4DNS[1][2], unit->unit_MBIMIPConfig.IPv4DNS[1][3] );
	}

	if ( unit->unit_MBIMIPType & MBIM_IPV6 )
	{
		if ( unit->unit_MBIMIPConfig.IPv6Automatic )
		{
			used += snprintf( info + used, sizeof( info ) - used, "IPv6 SLAAC\n" );

			if ( ValidIPv6DNS( unit->unit_MBIMIPConfig.IPv6Address ) )
			{
				used = AppendIPv6( info, sizeof( info ), used, "IPv6LinkLocal",
					unit->unit_MBIMIPConfig.IPv6Address, unit->unit_MBIMIPConfig.IPv6Prefix );
			}
		}
		else
		{
			used = AppendIPv6( info, sizeof( info ), used, "IPv6", unit->unit_MBIMIPConfig.IPv6Address, unit->unit_MBIMIPConfig.IPv6Prefix );

			used = AppendIPv6( info, sizeof( info ), used, "IPv6Gateway", unit->unit_MBIMIPConfig.IPv6Gateway, -1 );
		}

		if ( ValidIPv6DNS( unit->unit_MBIMIPConfig.IPv6DNS[0] ) )
		{
			used = AppendIPv6( info, sizeof( info ), used, "IPv6DNS", unit->unit_MBIMIPConfig.IPv6DNS[0], -1 );
		}

		if ( ValidIPv6DNS( unit->unit_MBIMIPConfig.IPv6DNS[1] ) )
		{
			used = AppendIPv6( info, sizeof( info ), used, "IPv6DNS", unit->unit_MBIMIPConfig.IPv6DNS[1], -1 );
		}
	}

	snprintf( info + used, sizeof( info ) - used, "MTU %u\n", unit->unit_MBIMMTU );

	if ( USB2_SetEnv( IDOS, name, info, strlen( info ), GVF_GLOBAL_ONLY ) )
	{
		unit->unit_MBIMPublished = TRUE;
		unit->unit_MBIMPublishRetryTime = 0;
	}
	else
	{
		unit->unit_MBIMPublishRetryTime = MBIM_Now();

		IExec->DebugPrintF( "USB2 MBIM: could not write %s; use the configuration below\n", name );
	}

	unit->unit_MBIMConfigChanged = FALSE;

	IExec->DebugPrintF( "USB2 MBIM: %s", info );
}

// --

void
MBIM_Unpublish( struct devUnit *unit )
{
	char name[32];
	LONG error;

	if ( unit->unit_MBIMPublished )
	{
		ConfigName( unit, name, sizeof( name ) );

		if ( ! IDOS->DeleteVar( name, GVF_GLOBAL_ONLY ) )
		{
			error = IDOS->IoErr();

			if ( ( error != ERROR_OBJECT_NOT_FOUND ) && ( error != ERROR_DIR_NOT_FOUND ) )
			{
				unit->unit_MBIMPublishRetryTime = MBIM_Now();

				IExec->DebugPrintF( "USB2 MBIM: could not remove %s (DOS error %ld)\n", name, error );

				return;
			}
		}

		unit->unit_MBIMPublished = FALSE;
		unit->unit_MBIMPublishRetryTime = 0;
	}
}

// --
