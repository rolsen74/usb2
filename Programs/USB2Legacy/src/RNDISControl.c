
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define RNDIS_INIT 2
#define RNDIS_HALT 3
#define RNDIS_QUERY 4
#define RNDIS_COMPLETE 0x80000000U
#define RNDIS_CAPACITY 4096
#define RNDIS_DEVICE_CONNECTIONLESS 0x00000001U
#define RNDIS_MEDIUM_802_3 0U
#define RNDIS_STATUS_NOT_SUPPORTED 0xC00000BBU
#define RNDIS_STATUS_ADAPTER_NOT_READY 0xC0010011U
#define RNDIS_STATUS_INVALID_OID 0xC0010017U
#define RNDIS_OID_SUPPORTED_LIST 0x00010101U
#define RNDIS_OID_HARDWARE_STATUS 0x00010102U
#define RNDIS_OID_MEDIA_SUPPORTED 0x00010103U
#define RNDIS_OID_MEDIA_IN_USE 0x00010104U
#define RNDIS_OID_MAXIMUM_FRAME_SIZE 0x00010106U
#define RNDIS_OID_LINK_SPEED 0x00010107U
#define RNDIS_OID_VENDOR_ID 0x0001010cU
#define RNDIS_OID_VENDOR_DESCRIPTION 0x0001010dU
#define RNDIS_OID_MAXIMUM_TOTAL_SIZE 0x00010111U
#define RNDIS_OID_MEDIA_STATE 0x00010114U
#define RNDIS_OID_VENDOR_DRIVER_VERSION 0x00010116U
#define RNDIS_OID_PHYSICAL_MEDIUM 0x00010202U
#define RNDIS_OID_COUNTER_FIRST 0x00020101U
#define RNDIS_OID_COUNTER_LAST 0x00020105U
#define RNDIS_OID_PERMANENT_ADDRESS 0x01010101U
#define RNDIS_OID_CURRENT_ADDRESS 0x01010102U
#define RNDIS_OID_MAXIMUM_LIST_SIZE 0x01010104U
#define RNDIS_OID_802_11_BSSID 0x0d010101U
#define RNDIS_OID_802_11_SSID 0x0d010102U
#define RNDIS_OID_802_11_NETWORK_TYPES_SUPPORTED 0x0d010203U
#define RNDIS_OID_802_11_NETWORK_TYPE_IN_USE 0x0d010204U
#define RNDIS_SSID_MAX 32U
#define RNDIS_OID_802_11_INFRASTRUCTURE_MODE 0x0d010108U
#define RNDIS_OID_802_11_RSSI 0x0d010206U

enum RNDISQueryResult
{
	RNDIS_QUERY_FAILED,
	RNDIS_QUERY_OK,
	RNDIS_QUERY_UNSUPPORTED,
	RNDIS_QUERY_NOT_ASSOCIATED,
	RNDIS_QUERY_MODE_UNCONFIGURED
};

static const char * const PhysicalMedia[] =
{
	[0] = "unspecified",
	[1] = "wireless LAN",
	[2] = "cable modem",
	[3] = "phone line",
	[4] = "power line",
	[5] = "DSL",
	[6] = "Fibre Channel",
	[7] = "IEEE 1394",
	[8] = "wireless WAN",
	[9] = "native 802.11",
	[10] = "Bluetooth",
	[11] = "InfiniBand",
	[12] = "WiMAX",
	[13] = "ultra-wideband",
	[14] = "Ethernet (802.3)",
	[15] = "Token Ring",
	[16] = "IrDA",
	[17] = "wired WAN",
	[18] = "wired connection-oriented WAN",
	[19] = "other",
	[20] = "native 802.15.4"
};

static const char * const MediaNames[] =
{
	"Ethernet (802.3)", "Token Ring (802.5)", "FDDI", "WAN", "LocalTalk", "Ethernet (DIX)",
	"ARCNET raw", "ARCNET 878.2", "ATM", "wireless WAN", "IrDA", "broadcast PC",
	"connection-oriented WAN", "IEEE 1394", "InfiniBand", "tunnel", "native 802.11",
	"loopback", "WiMAX", "IP"
};

static const char * const DiagnosticNames[] =
{
	[LEGACY_RNDIS_LINK] = "link",
	[LEGACY_RNDIS_PHYSICAL_MEDIUM] = "physical medium",
	[LEGACY_RNDIS_FRAME_LIMITS] = "frame limit",
	[LEGACY_RNDIS_HARDWARE_STATUS] = "hardware status",
	[LEGACY_RNDIS_STATION_ADDRESSES] = "station address",
	[LEGACY_RNDIS_PACKET_COUNTERS] = "packet counter",
	[LEGACY_RNDIS_VENDOR_INFO] = "vendor information",
	[LEGACY_RNDIS_MEDIA] = "media",
	[LEGACY_RNDIS_MULTICAST_CAPACITY] = "multicast capacity",
	[LEGACY_RNDIS_SIGNAL] = "Wi-Fi signal strength",
	[LEGACY_RNDIS_ASSOCIATION] = "Wi-Fi association",
	[LEGACY_RNDIS_NETWORK_TYPES] = "Wi-Fi network type",
	[LEGACY_RNDIS_INFRASTRUCTURE] = "Wi-Fi infrastructure mode"
};

static const char *const CounterNames[] =
{
	"Transmit successes", "Receive successes", "Transmit errors", "Receive errors", "Receive drops (no buffer)"
};

static const char * const HardwareStates[] =
{
	"ready", "initializing", "resetting", "closing", "not ready"
};

// --

static U32
Read32( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

static void
Write32( U8 *data, U32 value )
{
	data[0] = value;
	data[1] = value >> 8;
	data[2] = value >> 16;
	data[3] = value >> 24;
}

// --

static S32
Send( struct USB2_Register *reg, U16 number, U32 command, U32 id, U8 *data, U16 size )
{
	Write32( data, command );

	Write32( data + 4, size );

	Write32( data + 8, id );

	return ( Legacy_Control( reg, REQTYPE_Class | REQTYPE_Interface, 0, 0, number, data, size ) == size );
}

// --

static U32
WaitReply( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number, U32 command, U32 id, U8 *data )
{
	U8 notification[8];
	U32 idx;
	U32 length;
	S32 actual;

	for ( idx = 0; idx < 8; idx++ )
	{
		actual = Legacy_InterruptRead( events, notification, sizeof( notification ) );

		if ( actual < 0 )
		{
			return ( 0 );
		}

		if ( ( actual != sizeof( notification ) ) ||
			( ( Read32( notification ) != 1 ) && ( Read32( notification ) != 0x01a1 ) ) )
		{
			continue;
		}

		actual = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, 1, 0, number,
			data, RNDIS_CAPACITY );

		if ( actual < 0 )
		{
			return ( 0 );
		}

		if ( actual < 16 )
		{
			continue;
		}

		length = Read32( data + 4 );

		if ( ( length < 16 ) || ( length > (U32) actual ) )
		{
			return ( 0 );
		}

		if ( ( Read32( data ) == ( command | RNDIS_COMPLETE ) ) && ( Read32( data + 8 ) == id ) )
		{
			return ( length );
		}
	}

	return ( 0 );
}

// --

static enum RNDISQueryResult
Query( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number, U32 id, U32 oid,
	U8 *reply, const U8 **info, U32 *size )
{
	U8 query[28];
	U32 length;
	U32 offset;
	U32 status;

	memset( query, 0, sizeof( query ) );

	Write32( query + 12, oid );

	if ( ! Send( reg, number, RNDIS_QUERY, id, query, sizeof( query ) ) )
	{
		return ( RNDIS_QUERY_FAILED );
	}

	length = WaitReply( reg, events, number, RNDIS_QUERY, id, reply );

	if ( length < 24 )
	{
		return ( RNDIS_QUERY_FAILED );
	}

	status = Read32( reply + 12 );

	*size = Read32( reply + 16 );

	offset = Read32( reply + 20 );

	// InformationBufferOffset is relative to RequestId at byte eight.
	*info = NULL;

	if ( *size )
	{
		if ( ( offset < 16 ) || ( offset > length - 8 ) || ( *size > length - 8 - offset ) )
		{
			return ( RNDIS_QUERY_FAILED );
		}

		*info = reply + 8 + offset;
	}
	else if ( offset )
	{
		return ( RNDIS_QUERY_FAILED );
	}

	if ( ( ! *size ) && ( ( status == RNDIS_STATUS_NOT_SUPPORTED ) || ( status == RNDIS_STATUS_INVALID_OID ) ) )
	{
		return ( RNDIS_QUERY_UNSUPPORTED );
	}

	if ( ( ! *size ) && ( ( oid == RNDIS_OID_802_11_RSSI ) || ( oid == RNDIS_OID_802_11_BSSID ) ) &&
		( status == RNDIS_STATUS_ADAPTER_NOT_READY ) )
	{
		return ( RNDIS_QUERY_NOT_ASSOCIATED );
	}

	if ( ( ! *size ) && ( oid == RNDIS_OID_802_11_INFRASTRUCTURE_MODE ) && ( status == RNDIS_STATUS_ADAPTER_NOT_READY ) )
	{
		return ( RNDIS_QUERY_MODE_UNCONFIGURED );
	}

	if ( status )
	{
		fprintf( stderr, "RNDIS OID 0x%08X returned status 0x%08X.\n", (unsigned) oid, (unsigned) status );

		return ( RNDIS_QUERY_FAILED );
	}

	return ( RNDIS_QUERY_OK );
}

// --

static enum RNDISQueryResult
ShowMediaList( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number, U32 *id, U8 *reply,
	U32 oid, const char *label, S32 advertised )
{
	enum RNDISQueryResult status;

	const U8 *info;
	U32 size;
	U32 offset;
	U32 value;

	status = RNDIS_QUERY_UNSUPPORTED;

	if ( advertised )
	{
		status = Query( reg, events, number, ( *id )++, oid, reply, &info, &size );
	}

	if ( status == RNDIS_QUERY_UNSUPPORTED )
	{
		printf( "%s unavailable\n", label );

		return ( status );
	}

	if ( ( status != RNDIS_QUERY_OK ) || ( size % 4 ) )
	{
		fprintf( stderr, "%s query failed.\n", label );

		return ( RNDIS_QUERY_FAILED );
	}

	if ( ! size )
	{
		printf( "%s none\n", label );
	}

	for ( offset = 0; offset < size; offset += 4 )
	{
		value = Read32( info + offset );

		if ( value < sizeof( MediaNames ) / sizeof( *MediaNames ) )
		{
			printf( "%s %s (0x%08X)\n", label, MediaNames[value], (unsigned) value );
		}
		else
		{
			printf( "%s 0x%08X\n", label, (unsigned) value );
		}
	}

	return ( RNDIS_QUERY_OK );
}

// --

static S32
ShowVendorDescription( const U8 *info, U32 size, const char *label )
{
	const U8 *end;

	end = size ? memchr( info, 0, size ) : NULL;

	if ( ! end )
	{
		fprintf( stderr, "%s reply has no terminator.\n", label );

		return ( FALSE );
	}

	printf( "%s ", label );

	while( info < end )
	{
		if ( ( *info >= 0x20 ) && ( *info <= 0x7e ) && ( *info != '\\' ) )
		{
			putchar( *info );
		}
		else
		{
			printf( "\\x%02X", (unsigned) *info );
		}

		info++;
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

static S32
ShowSSID( const U8 *info, U32 size, const char *label )
{
	U32 length;
	U32 idx;
	U8 byte;

	if ( size != 4 + RNDIS_SSID_MAX )
	{
		fprintf( stderr, "%s reply has an invalid length.\n", label );

		return ( FALSE );
	}

	length = Read32( info );

	if ( length > RNDIS_SSID_MAX )
	{
		fprintf( stderr, "%s length exceeds %u bytes.\n", label, RNDIS_SSID_MAX );

		return ( FALSE );
	}

	if ( ! length )
	{
		printf( "%s unavailable (adapter reports no associated SSID)\n", label );

		return ( TRUE );
	}

	printf( "%s \"", label );

	for ( idx = 0; idx < length; idx++ )
	{
		byte = info[4 + idx];

		if ( ( byte >= 0x20 ) && ( byte <= 0x7e ) && ( byte != '\\' ) && ( byte != '"' ) )
		{
			putchar( byte );
		}
		else
		{
			printf( "\\x%02X", (unsigned) byte );
		}
	}

	puts( "\"" );

	return ( TRUE );
}

// --

static void
PrintNetworkType( const char *label, U32 value, S32 current )
{
	static const char * const types[] = { "FHSS", "DSSS", "5 GHz OFDM", "2.4 GHz OFDM" };

	const char *name;

	name = ( value < sizeof( types ) / sizeof( *types ) ) ? types[value] : "unknown";

	if ( ( current ) && ( value == 4 ) )
	{
		name = "automatic";
	}

	printf( "%s %s (0x%08X)\n", label, name, (unsigned) value );
}

// --

static S32
ShowNetworkTypes( const U8 *info, U32 size, const char *label )
{
	U32 offset;

	if ( ( size < 8 ) || ( size % 4 ) || ( Read32( info ) != ( size - 4 ) / 4 ) )
	{
		fprintf( stderr, "%s reply has an invalid network type count.\n", label );

		return ( FALSE );
	}

	for ( offset = 4; offset < size; offset += 4 )
	{
		PrintNetworkType( label, Read32( info + offset ), FALSE );
	}

	return ( TRUE );
}

// --

static S32
ShowOIDValue( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number, U32 *id, U8 *reply,
	U32 oid, const char *label, S32 advertised )
{
	enum RNDISQueryResult status;

	const U8 *info;
	U32 size;
	U32 value;
	S32 address;
	S32 counter;

	address = ( oid == RNDIS_OID_PERMANENT_ADDRESS ) || ( oid == RNDIS_OID_CURRENT_ADDRESS ) ||
		( oid == RNDIS_OID_802_11_BSSID );
	counter = ( oid >= RNDIS_OID_COUNTER_FIRST ) && ( oid <= RNDIS_OID_COUNTER_LAST );

	if ( ! advertised )
	{
		printf( "%s unavailable (OID absent from supported list)\n", label );

		return ( TRUE );
	}

	status = Query( reg, events, number, ( *id )++, oid, reply, &info, &size );

	if ( status == RNDIS_QUERY_UNSUPPORTED )
	{
		printf( "%s unavailable (OID unsupported by device)\n", label );

		return ( TRUE );
	}

	if ( status == RNDIS_QUERY_MODE_UNCONFIGURED )
	{
		printf( "%s unavailable (adapter has no configured mode)\n", label );

		return ( TRUE );
	}

	if ( status == RNDIS_QUERY_NOT_ASSOCIATED )
	{
		printf( "%s unavailable (adapter is not associated)\n", label );

		return ( TRUE );
	}

	if ( ( status == RNDIS_QUERY_OK ) && ( oid == RNDIS_OID_VENDOR_DESCRIPTION ) )
	{
		return ( ShowVendorDescription( info, size, label ) );
	}

	if ( ( status == RNDIS_QUERY_OK ) && ( oid == RNDIS_OID_802_11_SSID ) )
	{
		return ( ShowSSID( info, size, label ) );
	}

	if ( ( status == RNDIS_QUERY_OK ) && ( oid == RNDIS_OID_802_11_NETWORK_TYPES_SUPPORTED ) )
	{
		return ( ShowNetworkTypes( info, size, label ) );
	}

	if ( ( status != RNDIS_QUERY_OK ) ||
		( ( size != ( address ? 6U : 4U ) ) && ( ( ! counter ) || ( size != 8 ) ) ) )
	{
		fprintf( stderr, "%s query failed.\n", label );

		return ( FALSE );
	}

	if ( address )
	{
		printf( "%s %02X:%02X:%02X:%02X:%02X:%02X\n", label,
			info[0], info[1], info[2], info[3], info[4], info[5] );

		return ( TRUE );
	}

	value = Read32( info );

	if ( counter )
	{
		U64 count;

		count = value;

		if ( size == 8 )
		{
			count |= (U64) Read32( info + 4 ) << 32;
		}

		printf( "%s %llu\n", label, (unsigned long long) count );

		return ( TRUE );
	}

	if ( oid == RNDIS_OID_LINK_SPEED )
	{
		printf( "%s %llu bps\n", label, (unsigned long long) value * 100 );
	}
	else if ( oid == RNDIS_OID_802_11_NETWORK_TYPE_IN_USE )
	{
		PrintNetworkType( label, value, TRUE );
	}
	else if ( oid == RNDIS_OID_802_11_INFRASTRUCTURE_MODE )
	{
		static const char * const modes[] = { "ad hoc", "infrastructure", "automatic" };

		printf( "%s %s (0x%08X)\n", label,
			value < sizeof( modes ) / sizeof( *modes ) ? modes[value] : "unknown", (unsigned) value );
	}
	else if ( oid == RNDIS_OID_802_11_RSSI )
	{
		printf( "%s %ld dBm\n", label, (long) (S32) value );
	}
	else if ( oid == RNDIS_OID_PHYSICAL_MEDIUM )
	{
		const char *medium;

		medium = value < sizeof( PhysicalMedia ) / sizeof( *PhysicalMedia ) ? PhysicalMedia[value] : NULL;

		printf( "%s %s (0x%08X)\n", label, medium ? medium : "unknown", (unsigned) value );
	}
	else if ( ( oid == RNDIS_OID_MAXIMUM_FRAME_SIZE ) || ( oid == RNDIS_OID_MAXIMUM_TOTAL_SIZE ) )
	{
		printf( "%s %u bytes\n", label, (unsigned) value );
	}
	else if ( oid == RNDIS_OID_MAXIMUM_LIST_SIZE )
	{
		printf( "%s %u addresses\n", label, (unsigned) value );
	}
	else if ( oid == RNDIS_OID_HARDWARE_STATUS )
	{
		printf( "%s %s (0x%08X)\n", label,
			value < sizeof( HardwareStates ) / sizeof( *HardwareStates ) ? HardwareStates[value] : "unknown",
			(unsigned) value );
	}
	else if ( oid == RNDIS_OID_VENDOR_ID )
	{
		printf( "%s %02X:%02X:%02X, NIC ID 0x%02X\n", label,
			(unsigned) info[0], (unsigned) info[1], (unsigned) info[2], (unsigned) info[3] );
	}
	else if ( oid == RNDIS_OID_VENDOR_DRIVER_VERSION )
	{
		printf( "%s %u.%u\n", label, (unsigned) ( value >> 16 ), (unsigned) ( value & 0xffff ) );
	}
	else
	{
		switch ( value )
		{
			case 0:
				printf( "%s connected\n", label );

				break;

			case 1:
				printf( "%s disconnected\n", label );

				break;

			default:
				printf( "%s unknown (%u)\n", label, (unsigned) value );

				break;
		}
	}

	return ( TRUE );
}

// --

static S32
Describe( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number, U8 *reply, U32 *id, enum LegacyRNDISMode mode )
{
	const U8 *info;
	U32 status;
	U32 length;
	U32 size;
	U32 idx;
	U32 oid;
	U32 counters;
	S32 media_state;
	S32 link_speed;
	S32 physical_medium;
	S32 frame_size;
	S32 total_size;
	S32 hardware_status;
	S32 permanent_address;
	S32 current_address;
	S32 multicast_capacity;
	S32 vendor_id;
	S32 vendor_version;
	S32 vendor_description;
	S32 media_supported;
	S32 media_in_use;
	S32 signal;
	S32 bssid;
	S32 ssid;
	S32 network_types;
	S32 network_type_in_use;
	S32 infrastructure;

	media_state = FALSE;
	link_speed = FALSE;
	physical_medium = FALSE;
	frame_size = FALSE;
	total_size = FALSE;
	hardware_status = FALSE;
	permanent_address = FALSE;
	current_address = FALSE;
	multicast_capacity = FALSE;
	counters = 0;
	vendor_id = FALSE;
	vendor_version = FALSE;
	vendor_description = FALSE;
	media_supported = FALSE;
	media_in_use = FALSE;
	signal = FALSE;
	bssid = FALSE;
	ssid = FALSE;
	network_types = FALSE;
	network_type_in_use = FALSE;
	infrastructure = FALSE;

	length = WaitReply( reg, events, number, RNDIS_INIT, 1, reply );

	if ( ! length )
	{
		return ( FALSE );
	}

	status = Read32( reply + 12 );

	if ( status )
	{
		fprintf( stderr, "RNDIS initialization returned status 0x%08X.\n", (unsigned) status );

		return ( FALSE );
	}

	if ( length < 52 )
	{
		return ( FALSE );
	}

	printf( "RNDIS %u.%u, medium %u, maximum transfer %u bytes\n", (unsigned) Read32( reply + 16 ),
		(unsigned) Read32( reply + 20 ), (unsigned) Read32( reply + 28 ), (unsigned) Read32( reply + 36 ) );

	if ( ( mode != LEGACY_RNDIS_OIDS ) && ( Read32( reply + 24 ) != RNDIS_DEVICE_CONNECTIONLESS ) )
	{
		fprintf( stderr, "RNDIS %s diagnostics require a connectionless device.\n", DiagnosticNames[mode] );

		return ( FALSE );
	}

	if ( ( ( mode == LEGACY_RNDIS_STATION_ADDRESSES ) || ( mode == LEGACY_RNDIS_MULTICAST_CAPACITY ) ) &&
		( Read32( reply + 28 ) != RNDIS_MEDIUM_802_3 ) )
	{
		fprintf( stderr, "RNDIS %s diagnostics require the 802.3 medium.\n", DiagnosticNames[mode] );

		return ( FALSE );
	}

	if ( ( Query( reg, events, number, ( *id )++, RNDIS_OID_SUPPORTED_LIST, reply, &info, &size ) != RNDIS_QUERY_OK ) ||
		( ! size ) || ( size % 4 ) )
	{
		fputs( "RNDIS supported OID list query failed.\n", stderr );

		return ( FALSE );
	}

	for ( idx = 0; idx < size; idx += 4 )
	{
		oid = Read32( info + idx );

		if ( mode == LEGACY_RNDIS_LINK )
		{
			media_state |= oid == RNDIS_OID_MEDIA_STATE;
			link_speed |= oid == RNDIS_OID_LINK_SPEED;
		}
		else if ( mode == LEGACY_RNDIS_SIGNAL )
		{
			signal |= oid == RNDIS_OID_802_11_RSSI;
		}
		else if ( mode == LEGACY_RNDIS_ASSOCIATION )
		{
			bssid |= oid == RNDIS_OID_802_11_BSSID;
			ssid |= oid == RNDIS_OID_802_11_SSID;
		}
		else if ( mode == LEGACY_RNDIS_INFRASTRUCTURE )
		{
			infrastructure |= oid == RNDIS_OID_802_11_INFRASTRUCTURE_MODE;
		}
		else if ( mode == LEGACY_RNDIS_NETWORK_TYPES )
		{
			network_types |= oid == RNDIS_OID_802_11_NETWORK_TYPES_SUPPORTED;
			network_type_in_use |= oid == RNDIS_OID_802_11_NETWORK_TYPE_IN_USE;
		}
		else if ( mode == LEGACY_RNDIS_PHYSICAL_MEDIUM )
		{
			physical_medium |= oid == RNDIS_OID_PHYSICAL_MEDIUM;
		}
		else if ( mode == LEGACY_RNDIS_FRAME_LIMITS )
		{
			frame_size |= oid == RNDIS_OID_MAXIMUM_FRAME_SIZE;
			total_size |= oid == RNDIS_OID_MAXIMUM_TOTAL_SIZE;
		}
		else if ( mode == LEGACY_RNDIS_HARDWARE_STATUS )
		{
			hardware_status |= oid == RNDIS_OID_HARDWARE_STATUS;
		}
		else if ( mode == LEGACY_RNDIS_STATION_ADDRESSES )
		{
			permanent_address |= oid == RNDIS_OID_PERMANENT_ADDRESS;
			current_address |= oid == RNDIS_OID_CURRENT_ADDRESS;
		}
		else if ( mode == LEGACY_RNDIS_MULTICAST_CAPACITY )
		{
			multicast_capacity |= oid == RNDIS_OID_MAXIMUM_LIST_SIZE;
		}
		else if ( mode == LEGACY_RNDIS_PACKET_COUNTERS )
		{
			if ( ( oid >= RNDIS_OID_COUNTER_FIRST ) && ( oid <= RNDIS_OID_COUNTER_LAST ) )
			{
				counters |= 1U << ( oid - RNDIS_OID_COUNTER_FIRST );
			}
		}
		else if ( mode == LEGACY_RNDIS_VENDOR_INFO )
		{
			vendor_id |= oid == RNDIS_OID_VENDOR_ID;
			vendor_version |= oid == RNDIS_OID_VENDOR_DRIVER_VERSION;
			vendor_description |= oid == RNDIS_OID_VENDOR_DESCRIPTION;
		}
		else if ( mode == LEGACY_RNDIS_MEDIA )
		{
			media_supported |= oid == RNDIS_OID_MEDIA_SUPPORTED;
			media_in_use |= oid == RNDIS_OID_MEDIA_IN_USE;
		}
		else
		{
			printf( "OID 0x%08X\n", (unsigned) oid );
		}
	}

	if ( mode == LEGACY_RNDIS_LINK )
	{
		return ( ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_MEDIA_STATE, "Media state", media_state ) ) &&
			( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_LINK_SPEED, "Maximum link speed", link_speed ) ) );
	}

	if ( mode == LEGACY_RNDIS_SIGNAL )
	{
		return ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_802_11_RSSI,
			"Wi-Fi signal strength", signal ) );
	}

	if ( mode == LEGACY_RNDIS_ASSOCIATION )
	{
		S32 bssid_ok;
		S32 ssid_ok;

		bssid_ok = ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_802_11_BSSID, "Wi-Fi BSSID", bssid );

		ssid_ok = ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_802_11_SSID, "Wi-Fi SSID", ssid );

		return ( ( bssid_ok ) && ( ssid_ok ) );
	}

	if ( mode == LEGACY_RNDIS_INFRASTRUCTURE )
	{
		return ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_802_11_INFRASTRUCTURE_MODE,
			"Wi-Fi infrastructure mode", infrastructure ) );
	}

	if ( mode == LEGACY_RNDIS_NETWORK_TYPES )
	{
		S32 supported_ok;
		S32 current_ok;

		supported_ok = ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_802_11_NETWORK_TYPES_SUPPORTED,
			"Supported Wi-Fi network type", network_types );

		current_ok = ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_802_11_NETWORK_TYPE_IN_USE,
			"Current Wi-Fi network type", network_type_in_use );

		return ( ( supported_ok ) && ( current_ok ) );
	}

	if ( mode == LEGACY_RNDIS_PHYSICAL_MEDIUM )
	{
		return ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_PHYSICAL_MEDIUM, "Physical medium", physical_medium ) );
	}

	if ( mode == LEGACY_RNDIS_FRAME_LIMITS )
	{
		return ( ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_MAXIMUM_FRAME_SIZE,
			"Maximum frame size", frame_size ) ) && ( ShowOIDValue( reg, events, number, id, reply,
			RNDIS_OID_MAXIMUM_TOTAL_SIZE, "Maximum total packet size", total_size ) ) );
	}

	if ( mode == LEGACY_RNDIS_HARDWARE_STATUS )
	{
		return ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_HARDWARE_STATUS,
			"Hardware status", hardware_status ) );
	}

	if ( mode == LEGACY_RNDIS_STATION_ADDRESSES )
	{
		return ( ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_PERMANENT_ADDRESS,
			"Permanent station address", permanent_address ) ) && ( ShowOIDValue( reg, events, number, id, reply,
			RNDIS_OID_CURRENT_ADDRESS, "Current station address", current_address ) ) );
	}

	if ( mode == LEGACY_RNDIS_MULTICAST_CAPACITY )
	{
		return ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_MAXIMUM_LIST_SIZE,
			"Multicast capacity", multicast_capacity ) );
	}

	if ( mode == LEGACY_RNDIS_PACKET_COUNTERS )
	{
		for ( idx = 0; idx < sizeof( CounterNames ) / sizeof( *CounterNames ); idx++ )
		{
			if ( ! ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_COUNTER_FIRST + idx,
				CounterNames[idx], ( counters & ( 1U << idx ) ) != 0 ) )
			{
				return ( FALSE );
			}
		}
	}

	if ( mode == LEGACY_RNDIS_VENDOR_INFO )
	{
		return ( ( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_VENDOR_ID,
			"IEEE vendor code", vendor_id ) ) && ( ShowOIDValue( reg, events, number, id, reply,
			RNDIS_OID_VENDOR_DRIVER_VERSION, "Vendor driver version", vendor_version ) ) &&
			( ShowOIDValue( reg, events, number, id, reply, RNDIS_OID_VENDOR_DESCRIPTION,
				"Vendor description", vendor_description ) ) );
	}

	if ( mode == LEGACY_RNDIS_MEDIA )
	{
		enum RNDISQueryResult supported;
		enum RNDISQueryResult in_use;

		supported = ShowMediaList( reg, events, number, id, reply, RNDIS_OID_MEDIA_SUPPORTED,
			"Media supported", media_supported );

		in_use = ShowMediaList( reg, events, number, id, reply, RNDIS_OID_MEDIA_IN_USE,
			"Media in use", media_in_use );

		return ( ( supported != RNDIS_QUERY_FAILED ) && ( in_use != RNDIS_QUERY_FAILED ) &&
			( ( supported == RNDIS_QUERY_OK ) || ( in_use == RNDIS_QUERY_OK ) ) );
	}

	return ( TRUE );
}

// --

S32
Legacy_RNDIS( struct USB2_Register *reg, const struct LegacyTarget *target, enum LegacyRNDISMode mode )
{
	struct USB2_EPResource *events;

	U8 init[24];
	U8 halt[12];
	U8 *reply;
	U32 id;
	U16 number;
	S32 result;
	S32 stopped;

	events = Legacy_InterruptInput( reg, target );

	if ( ! events )
	{
		return ( FALSE );
	}

	result = FALSE;

	reply = malloc( RNDIS_CAPACITY );

	if ( reply )
	{
		number = target->Interface.IFC_Num;
		id = 2;

		memset( init, 0, sizeof( init ) );

		Write32( init + 12, 1 );

		Write32( init + 20, RNDIS_CAPACITY );

		if ( Send( reg, number, RNDIS_INIT, 1, init, sizeof( init ) ) )
		{
			result = Describe( reg, events, number, reply, &id, mode );

			stopped = Send( reg, number, RNDIS_HALT, id, halt, sizeof( halt ) );

			result = result && stopped;
		}

		free( reply );
	}

	USB2_EPRes_Release( events );

	return ( result );
}

// --
