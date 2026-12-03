
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"

#include <stdio.h>

// --

#define MBIM_CID_DEVICE_CAPS 1U
#define MBIM_CID_SUBSCRIBER_READY 2U
#define MBIM_CID_RADIO_STATE 3U
#define MBIM_CID_PIN 4U
#define MBIM_CID_PIN_LIST 5U
#define MBIM_CID_HOME_PROVIDER 6U
#define MBIM_CID_PREFERRED_PROVIDERS 7U
#define MBIM_CID_VISIBLE_PROVIDERS 8U
#define MBIM_VISIBLE_FULL_SCAN 0U
#define MBIM_CID_REGISTER_STATE 9U
#define MBIM_CID_PACKET_SERVICE 10U
#define MBIM_CID_SIGNAL_STATE 11U
#define MBIM_CID_PROVISIONED_CONTEXTS 13U
#define MBIM_CID_IP_CONFIGURATION 15U
#define MBIM_STATUS_CONTEXT_NOT_ACTIVATED 16U
#define MBIM_CID_DEVICE_SERVICES 16U
#define MBIM_CID_PACKET_STATISTICS 20U
#define MBIM_CID_IP_PACKET_FILTERS 23U
#define MBIM_CID_SMS_CONFIGURATION 1U
#define MBIM_SMS_CONFIGURATION_SIZE 24U
#define MBIM_UUID_SIZE 16U
#define MBIM_UUID_TEXT_SIZE 37U
#define MBIM_DEVICE_CAPS_INFO_SIZE 64U
#define MBIM_SIGNAL_UNKNOWN 99U
#define MBIM_PIN_ATTEMPTS_UNKNOWN 0xffffffffU
#define MBIM_PIN_LENGTH_UNKNOWN 0xffffffffU
#define MBIM_ARRAY_HEADER 4U
#define MBIM_ARRAY_REF_SIZE 8U
#define MBIM_CONTEXT_SIZE 52U
#define MBIM_PACKET_FILTERS_HEADER 8U
#define MBIM_PACKET_FILTER_HEADER 12U
#define MBIM_PACKET_FILTER_MAX 192U

// --

static const U8 BasicConnect[MBIM_UUID_SIZE] =
{
	0xa2, 0x89, 0xcc, 0x33, 0xbc, 0xbb, 0x8b, 0x4f, 0xb6, 0xb0, 0x13, 0x3e, 0xc2, 0xaa, 0xe6, 0xdf
};

static const U8 SMSService[MBIM_UUID_SIZE] =
{
	0x53, 0x3f, 0xbe, 0xeb, 0x14, 0xfe, 0x44, 0x67, 0x9f, 0x90, 0x33, 0xa2, 0x23, 0xe5, 0x6c, 0x3f
};

static const char * const PinTypes[] =
{
	"unknown", "custom", "PIN1", "PIN2", "device SIM PIN", "first SIM PIN",
	"network PIN", "network subset PIN", "service provider PIN", "corporate PIN",
	"subsidy PIN", "PUK1", "PUK2", "first SIM PUK", "network PUK",
	"network subset PUK", "service provider PUK", "corporate PUK"
};

// PIN_LIST places Custom after the nine standardized PIN descriptors.
static const U8 PinListTypes[MBIM_PIN_DESC_COUNT] = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 1 };
static const char * const PinModes[] = { "unsupported", "enabled", "disabled" };
static const char * const PinFormats[] = { "unknown", "numeric", "alphanumeric" };

static const char * const RegisterStates[] =
{
	"unknown", "deregistered", "searching", "home", "roaming", "preferred roaming partner", "denied"
};

static const char * const RegisterModes[] =
{
	"unknown", "automatic", "manual"
};

// --

static U32
ServiceCommand( struct Session *session, U8 *buffer, const U8 *service, U32 cid, U32 type, const U8 *info, U16 info_size, U32 *status )
{
	U8 request[MBIM_COMMAND_HEADER + MBIM_IP_INFO_SIZE];
	U32 transaction;
	U32 length;
	U16 size;
	BOOL sent;

	if ( info_size > sizeof( request ) - MBIM_COMMAND_HEADER )
	{
		return ( 0 );
	}

	size = MBIM_COMMAND_HEADER + info_size;
	transaction = ++session->Transaction;

	memset( request, 0, MBIM_COMMAND_HEADER );

	Put32( request + 12, 1 );

	memcpy( request + 20, service, MBIM_UUID_SIZE );

	Put32( request + 36, cid );

	Put32( request + 40, type );

	Put32( request + 44, info_size );

	if ( info_size )
	{
		memcpy( request + MBIM_COMMAND_HEADER, info, info_size );
	}

	sent = MBIM_Exchange( session, request, MBIM_COMMAND, size, transaction );

	if ( ( service == BasicConnect ) && ( cid == MBIM_CID_PIN ) && ( type ) )
	{
		volatile U8 *secret;

		secret = request + MBIM_COMMAND_HEADER;

		while ( info_size )
		{
			*secret++ = 0;
			info_size--;
		}
	}

	if ( ! sent )
	{
		return ( 0 );
	}

	length = MBIM_Response( session, buffer, MBIM_COMMAND_DONE, transaction,
		( service == BasicConnect ) && ( cid == MBIM_CID_VISIBLE_PROVIDERS ) );

	if ( ( length < MBIM_COMMAND_HEADER ) || ( Get32( buffer + 12 ) != 1 ) || ( Get32( buffer + 16 ) ) ||
		( memcmp( buffer + 20, service, MBIM_UUID_SIZE ) ) ||
		( Get32( buffer + 36 ) != cid ) ||
		( Get32( buffer + 44 ) > length - MBIM_COMMAND_HEADER ) )
	{
		return ( 0 );
	}

	if ( status )
	{
		*status = Get32( buffer + 40 );
	}
	else if ( Get32( buffer + 40 ) )
	{
		return ( 0 );
	}

	return ( length );
}

// --

U32
MBIM_PinCommand( struct Session *session, U8 *buffer, const U8 *info, U16 size, U32 *status )
{
	return ( ServiceCommand( session, buffer, BasicConnect, MBIM_CID_PIN, ( info ) ? 1 : 0, info, size, status ) );
}

// --

static U32
BasicQuery( struct Session *session, U8 *buffer, U32 cid )
{
	return ( ServiceCommand( session, buffer, BasicConnect, cid, 0, NULL, 0, NULL ) );
}

// --

static void
ShowDeviceVersions( const U8 *info, U32 size );

// --

static void
ShowCapabilityFlags( const char *label, U32 flags, const char *const *names, U32 count )
{
	U32 idx;

	Printf( "%s $%08lx", label, flags );

	for ( idx = 0; idx < count; idx++ )
	{
		if ( flags & ( 1U << idx ) )
		{
			Printf( " %s", names[idx] );
		}
	}

	Printf( "\n" );
}

// --

static BOOL
ShowCapabilities( struct Session *session, const U8 *buffer, U32 length )
{
	static const char *const device_types[] = { "unknown", "embedded", "removable", "remote" };
	static const char *const voice_classes[] = { "unknown", "no voice", "separate voice and data", "simultaneous voice and data" };
	static const char *const sim_classes[] = { "logical SIM", "removable SIM" };
	static const char *const sms_caps[] = { "PDU receive", "PDU send", "text receive", "text send" };
	static const char *const control_caps[] = { "manual registration", "hardware radio switch",
		"CDMA Mobile IP", "CDMA Simple IP", "multiple carriers" };
	const U8 *info;
	U32 device;
	U32 voice;
	U32 size;

	if ( ! length )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	if ( size < MBIM_DEVICE_CAPS_INFO_SIZE )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, cellular class $%08lx, data classes $%08lx, max sessions %lu\n",
		(U32) session->Interface, Get32( buffer + 52 ), Get32( buffer + 64 ), Get32( buffer + 76 ) );

	info = buffer + MBIM_COMMAND_HEADER;

	device = Get32( info );

	voice = Get32( info + 8 );

	Printf( "Device type %s (%lu), voice class %s (%lu)\n",
		device < sizeof( device_types ) / sizeof( *device_types ) ? device_types[device] : "unknown", device,
		voice < sizeof( voice_classes ) / sizeof( *voice_classes ) ? voice_classes[voice] : "unknown", voice );

	ShowCapabilityFlags( "SIM classes", Get32( info + 12 ), sim_classes, sizeof( sim_classes ) / sizeof( *sim_classes ) );

	ShowCapabilityFlags( "SMS capabilities", Get32( info + 20 ), sms_caps, sizeof( sms_caps ) / sizeof( *sms_caps ) );

	ShowCapabilityFlags( "Control capabilities", Get32( info + 24 ), control_caps, sizeof( control_caps ) / sizeof( *control_caps ) );

	ShowDeviceVersions( info, size );

	return ( TRUE );
}

// --

static BOOL
ReadRadioState( const U8 *buffer, U32 length, U32 *hardware, U32 *software )
{
	if ( ( length != MBIM_COMMAND_HEADER + 8 ) || ( Get32( buffer + 44 ) != 8 ) )
	{
		return ( FALSE );
	}

	*hardware = Get32( buffer + MBIM_COMMAND_HEADER );

	*software = Get32( buffer + MBIM_COMMAND_HEADER + 4 );

	return ( ( *hardware <= 1 ) && ( *software <= 1 ) );
}

// --

static BOOL
RadioProbe( struct Session *session, U8 *buffer, enum MBIMProbeMode mode )
{
	U8 setting[4];
	U32 wanted;
	U32 hardware;
	U32 software;
	U32 length;
	BOOL set;
	BOOL confirmed;

	set = mode != MBIM_PROBE_RADIO;
	confirmed = TRUE;
	wanted = mode == MBIM_PROBE_RADIO_ON;

	if ( set )
	{
		Put32( setting, wanted );

		length = ServiceCommand( session, buffer, BasicConnect, MBIM_CID_RADIO_STATE, 1, setting, sizeof( setting ), NULL );

		confirmed = ( ReadRadioState( buffer, length, &hardware, &software ) ) && ( software == wanted );

		if ( ! confirmed )
		{
			FPrintf( ErrorOutput(), "Could not confirm the MBIM software radio change. Checking current state.\n" );
		}
	}

	length = BasicQuery( session, buffer, MBIM_CID_RADIO_STATE );

	if ( ! ReadRadioState( buffer, length, &hardware, &software ) )
	{
		if ( set )
		{
			FPrintf( ErrorOutput(), "Could not read back the MBIM software radio state.\n" );
		}

		return ( FALSE );
	}

	Printf( "MBIM interface %lu, hardware radio %s, software radio %s\n",
		(U32) session->Interface, hardware ? "on" : "off", software ? "on" : "off" );

	if ( ( set ) && ( software != wanted ) )
	{
		FPrintf( ErrorOutput(), "MBIM software radio readback differs from the requested state.\n" );

		return ( FALSE );
	}

	return ( confirmed );
}

// --

static BOOL
ShowSignalState( struct Session *session, const U8 *buffer, U32 length )
{
	U32 rssi;
	U32 error_rate;

	if ( ( length != MBIM_COMMAND_HEADER + MBIM_SIGNAL_INFO_SIZE ) ||
		( Get32( buffer + 44 ) != MBIM_SIGNAL_INFO_SIZE ) )
	{
		return ( FALSE );
	}

	rssi = Get32( buffer + MBIM_COMMAND_HEADER );

	error_rate = Get32( buffer + MBIM_COMMAND_HEADER + 4 );

	if ( ( ( rssi > 31 ) && ( rssi != MBIM_SIGNAL_UNKNOWN ) ) ||
		( ( error_rate > 7 ) && ( error_rate != MBIM_SIGNAL_UNKNOWN ) ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, RSSI ", (U32) session->Interface );

	if ( rssi == MBIM_SIGNAL_UNKNOWN )
	{
		Printf( "unavailable" );
	}
	else if ( ! rssi )
	{
		Printf( "-113 dBm or lower" );
	}
	else if ( rssi == 31 )
	{
		Printf( "-51 dBm or higher" );
	}
	else
	{
		Printf( "%ld dBm", (S32) rssi * 2 - 113 );
	}

	if ( error_rate == MBIM_SIGNAL_UNKNOWN )
	{
		Printf( ", error rate unavailable\n" );
	}
	else
	{
		Printf( ", error rate code %lu\n", error_rate );
	}

	return ( TRUE );
}

// --

static BOOL
ShowPacketService( struct Session *session, const U8 *buffer, U32 length )
{
	static const char * const states[] = { "unknown", "attaching", "attached", "detaching", "detached" };

	const U8 *info;
	U32 state;
	U64 uplink;
	U64 downlink;

	if ( ( length != MBIM_COMMAND_HEADER + MBIM_PACKET_SERVICE_INFO_SIZE ) ||
		( Get32( buffer + 44 ) != MBIM_PACKET_SERVICE_INFO_SIZE ) )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	state = Get32( info + 4 );

	if ( state >= sizeof( states ) / sizeof( *states ) )
	{
		return ( FALSE );
	}

	uplink = Get32( info + 12 ) | ( (U64) Get32( info + 16 ) << 32 );
	downlink = Get32( info + 20 ) | ( (U64) Get32( info + 24 ) << 32 );

	printf( "MBIM interface %u, packet service %s, network error %u, highest available data class 0x%08X\n",
		(unsigned) session->Interface, states[state], (unsigned) Get32( info ), (unsigned) Get32( info + 8 ) );

	printf( "Uplink %llu bps, downlink %llu bps\n", (unsigned long long) uplink, (unsigned long long) downlink );

	return ( TRUE );
}

// --

static BOOL
ShowPacketStatistics( struct Session *session, const U8 *buffer, U32 length )
{
	const U8 *info;
	U64 in_octets;
	U64 in_packets;
	U64 out_octets;
	U64 out_packets;

	if ( ( length != MBIM_COMMAND_HEADER + MBIM_PACKET_STATISTICS_INFO_SIZE ) ||
		( Get32( buffer + 44 ) != MBIM_PACKET_STATISTICS_INFO_SIZE ) )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	in_octets = Get32( info + 8 ) | ( (U64) Get32( info + 12 ) << 32 );
	in_packets = Get32( info + 16 ) | ( (U64) Get32( info + 20 ) << 32 );
	out_octets = Get32( info + 24 ) | ( (U64) Get32( info + 28 ) << 32 );
	out_packets = Get32( info + 32 ) | ( (U64) Get32( info + 36 ) << 32 );

	printf( "MBIM interface %u packet statistics\n", (unsigned) session->Interface );

	printf( "Received %llu bytes, %llu packets, %u discards, %u errors\n",
		(unsigned long long) in_octets, (unsigned long long) in_packets,
		(unsigned) Get32( info ), (unsigned) Get32( info + 4 ) );

	printf( "Sent %llu bytes, %llu packets, %u discards, %u errors\n",
		(unsigned long long) out_octets, (unsigned long long) out_packets,
		(unsigned) Get32( info + 44 ), (unsigned) Get32( info + 40 ) );

	return ( TRUE );
}

// --

static BOOL
ShowSubscriberReady( struct Session *session, const U8 *buffer, U32 length )
{
	static const char * const states[] =
	{
		"not initialized",
		"initialized",
		"SIM not inserted",
		"bad SIM",
		"failure",
		"not activated",
		"device locked"
	};

	const U8 *info;
	U32 size;
	U32 state;

	if ( length < MBIM_COMMAND_HEADER + MBIM_SUBSCRIBER_READY_INFO_SIZE )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	if ( size != length - MBIM_COMMAND_HEADER )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	state = Get32( info );

	// Each telephone-number reference has a 32-bit offset and size.
	if ( ( state >= sizeof( states ) / sizeof( *states ) ) ||
		( Get32( info + 24 ) > ( size - MBIM_SUBSCRIBER_READY_INFO_SIZE ) / 8 ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, subscriber ready state: %s\n", (U32) session->Interface, states[state] );

	return ( TRUE );
}

// --

static BOOL
ShowPinState( struct Session *session, const U8 *buffer, U32 length )
{
	const U8 *info;
	U32 type;
	U32 state;
	U32 attempts;

	if ( ( length != MBIM_COMMAND_HEADER + MBIM_PIN_INFO_SIZE ) ||
		( Get32( buffer + 44 ) != MBIM_PIN_INFO_SIZE ) )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	type = Get32( info );

	state = Get32( info + 4 );

	attempts = Get32( info + 8 );

	if ( state > 1 )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, PIN state %s, type %s (%lu)",
		(U32) session->Interface, state ? "locked" : "unlocked",
		type < sizeof( PinTypes ) / sizeof( *PinTypes ) ? PinTypes[type] : "unknown", type );

	if ( attempts == MBIM_PIN_ATTEMPTS_UNKNOWN )
	{
		Printf( ", remaining attempts unavailable\n" );
	}
	else
	{
		Printf( ", remaining attempts %lu\n", attempts );
	}

	return ( TRUE );
}

// --

static void
ShowPinLength( const char *label, U32 length )
{
	if ( length == MBIM_PIN_LENGTH_UNKNOWN )
	{
		Printf( ", %s unavailable", label );
	}
	else
	{
		Printf( ", %s %lu", label, length );
	}
}

// --

static BOOL
ShowPinList( struct Session *session, const U8 *buffer, U32 length )
{
	const U8 *info;
	U32 idx;
	U32 mode;
	U32 format;

	if ( ( length != MBIM_COMMAND_HEADER + MBIM_PIN_LIST_INFO_SIZE ) ||
		( Get32( buffer + 44 ) != MBIM_PIN_LIST_INFO_SIZE ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, PIN capabilities\n", (U32) session->Interface );

	info = buffer + MBIM_COMMAND_HEADER;

	for ( idx = 0; idx < MBIM_PIN_DESC_COUNT; idx++, info += MBIM_PIN_DESC_SIZE )
	{
		mode = Get32( info );

		format = Get32( info + 4 );

		Printf( "  %s, mode %s (%lu), format %s (%lu)",
			PinTypes[PinListTypes[idx]], mode < sizeof( PinModes ) / sizeof( *PinModes ) ? PinModes[mode] : "unknown",
			mode, format < sizeof( PinFormats ) / sizeof( *PinFormats ) ? PinFormats[format] : "unknown", format );

		ShowPinLength( "minimum length", Get32( info + 8 ) );

		ShowPinLength( "maximum length", Get32( info + 12 ) );

		Printf( "\n" );
	}

	return ( TRUE );
}

// --

static BOOL
ShowRegisterState( struct Session *session, const U8 *buffer, U32 length )
{
	const U8 *info;
	U32 state;
	U32 mode;

	if ( ( length < MBIM_COMMAND_HEADER + MBIM_REGISTER_INFO_SIZE ) ||
		( Get32( buffer + 44 ) < MBIM_REGISTER_INFO_SIZE ) )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	state = Get32( info + 4 );

	mode = Get32( info + 8 );

	Printf( "MBIM interface %lu, registration state %s (%lu), mode %s (%lu)\n", (U32) session->Interface,
		state < sizeof( RegisterStates ) / sizeof( *RegisterStates ) ? RegisterStates[state] : "unknown", state,
		mode < sizeof( RegisterModes ) / sizeof( *RegisterModes ) ? RegisterModes[mode] : "unknown", mode );

	// The three string references lie between the cellular class and the flags.
	Printf( "Network error %lu, available data classes $%08lx, current cellular class $%08lx, registration flags $%08lx\n",
		Get32( info ), Get32( info + 12 ), Get32( info + 16 ), Get32( info + 44 ) );

	return ( TRUE );
}

// --

static BOOL
ValidInfoString( U32 offset, U32 length, U32 size, U32 minimum )
{
	if ( ! length )
	{
		return ( ! offset );
	}

	return ( ( offset >= minimum ) && ( ! ( offset & 3 ) ) &&
		( ! ( length & 1 ) ) && ( offset <= size ) && ( length <= size - offset ) );
}

// --

static void
ShowInfoString( const char *label, const U8 *data, U32 size )
{
	static const char hex[] = "0123456789ABCDEF";

	char escaped[7];
	U32 idx;
	U32 value;

	escaped[0] = '\\';
	escaped[1] = 'u';
	escaped[6] = 0;

	Printf( "%s: ", label );

	if ( ! size )
	{
		Printf( "unavailable" );
	}

	for ( idx = 0; idx < size; idx += 2 )
	{
		value = data[idx] | ( (U32) data[idx + 1] << 8 );

		if ( ( value >= 0x20 ) && ( value <= 0x7e ) && ( value != '\\' ) )
		{
			Printf( "%c", value );
		}
		else
		{
			escaped[2] = hex[ value >> 12 ];
			escaped[3] = hex[ ( value >> 8 ) & 15 ];
			escaped[4] = hex[ ( value >> 4 ) & 15 ];
			escaped[5] = hex[ value & 15 ];

			Printf( "%s", escaped );
		}
	}

	Printf( "\n" );
}

// --

static void
ShowDeviceVersions( const U8 *info, U32 size )
{
	static const struct
	{
		U32 MaxLength;
		const char *Label;
	} fields[] =
	{
		{ 22, NULL },
		{ 36, NULL },
		{ 60, "Firmware information" },
		{ 60, "Hardware information" }
	};

	U32 offsets[sizeof( fields ) / sizeof( *fields )];
	U32 lengths[sizeof( fields ) / sizeof( *fields )];
	U32 idx;
	U32 prior;

	// CustomDataClass, DeviceId, FirmwareInfo and HardwareInfo share one buffer.
	for ( idx = 0; idx < sizeof( fields ) / sizeof( *fields ); idx++ )
	{
		offsets[idx] = Get32( info + 32 + idx * 8 );

		lengths[idx] = Get32( info + 36 + idx * 8 );

		if ( ( lengths[idx] > fields[idx].MaxLength ) ||
			( ! ValidInfoString( offsets[idx], lengths[idx], size, MBIM_DEVICE_CAPS_INFO_SIZE ) ) )
		{
			return;
		}

		for ( prior = 0; prior < idx; prior++ )
		{
			if ( ( lengths[idx] ) && ( lengths[prior] ) &&
				( offsets[idx] < offsets[prior] + lengths[prior] ) && ( offsets[prior] < offsets[idx] + lengths[idx] ) )
			{
				return;
			}
		}
	}

	for ( idx = 0; idx < sizeof( fields ) / sizeof( *fields ); idx++ )
	{
		if ( ( fields[idx].Label ) && ( lengths[idx] ) )
		{
			ShowInfoString( fields[idx].Label, info + offsets[idx], lengths[idx] );
		}
	}
}

// --

static BOOL
ValidProvider( const U8 *info, U32 size )
{
	U32 id_offset;
	U32 id_length;
	U32 name_offset;
	U32 name_length;

	if ( size < MBIM_PROVIDER_INFO_SIZE )
	{
		return ( FALSE );
	}

	id_offset = Get32( info );

	id_length = Get32( info + 4 );

	name_offset = Get32( info + 12 );

	name_length = Get32( info + 16 );

	if ( ( ! ValidInfoString( id_offset, id_length, size, MBIM_PROVIDER_INFO_SIZE ) ) ||
		( ! ValidInfoString( name_offset, name_length, size, MBIM_PROVIDER_INFO_SIZE ) ) )
	{
		return ( FALSE );
	}

	if ( ( id_length ) && ( name_length ) &&
		( id_offset < name_offset + name_length ) && ( name_offset < id_offset + id_length ) )
	{
		return ( FALSE );
	}

	return ( TRUE );
}

// --

static void
ShowProvider( const U8 *info )
{
	ShowInfoString( "Provider ID", info + Get32( info ), Get32( info + 4 ) );

	ShowInfoString( "Provider name", info + Get32( info + 12 ), Get32( info + 16 ) );
}

// --

static BOOL
ShowHomeProvider( struct Session *session, const U8 *buffer, U32 length )
{
	const U8 *info;
	U32 size;

	if ( length < MBIM_COMMAND_HEADER + MBIM_PROVIDER_INFO_SIZE )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	info = buffer + MBIM_COMMAND_HEADER;

	if ( ( size != length - MBIM_COMMAND_HEADER ) || ( ! ValidProvider( info, size ) ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, home provider\n", (U32) session->Interface );

	ShowProvider( info );

	return ( TRUE );
}

// --

static BOOL
ValidRefList( const U8 *info, U32 size, U32 count, U32 header_size, U32 element_size, BOOL ( *validate )( const U8 *, U32 ) )
{
	const U8 *ref;
	const U8 *other;
	U32 table_end;
	U32 index;
	U32 prior;
	U32 offset;
	U32 length;
	U32 prior_offset;
	U32 prior_length;

	if ( size < header_size )
	{
		return ( FALSE );
	}

	if ( ! count )
	{
		return ( size == header_size );
	}

	if ( count > ( size - header_size ) / ( MBIM_ARRAY_REF_SIZE + element_size ) )
	{
		return ( FALSE );
	}

	table_end = header_size + count * MBIM_ARRAY_REF_SIZE;
	ref = info + header_size;

	for ( index = 0; index < count; index++, ref += MBIM_ARRAY_REF_SIZE )
	{
		offset = Get32( ref );

		length = Get32( ref + 4 );

		if ( ( offset < table_end ) || ( offset > size ) || ( offset & 3 ) ||
			( length > size - offset ) || ( ! validate( info + offset, length ) ) )
		{
			return ( FALSE );
		}

		other = info + header_size;

		for ( prior = 0; prior < index; prior++, other += MBIM_ARRAY_REF_SIZE )
		{
			prior_offset = Get32( other );

			prior_length = Get32( other + 4 );

			if ( ( offset < prior_offset + prior_length ) && ( prior_offset < offset + length ) )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

static BOOL
ShowProviders( struct Session *session, const U8 *buffer, U32 length, BOOL visible )
{
	static const char *const states[] =
	{
		"home", "forbidden", "preferred", "visible", "registered", "preferred multicarrier"
	};

	const U8 *info;
	const U8 *provider;
	const U8 *ref;
	U32 size;
	U32 count;
	U32 index;

	if ( length < MBIM_COMMAND_HEADER + MBIM_ARRAY_HEADER )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	if ( size != length - MBIM_COMMAND_HEADER )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	count = Get32( info );

	if ( ! ValidRefList( info, size, count, MBIM_ARRAY_HEADER, MBIM_PROVIDER_INFO_SIZE, ValidProvider ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, %s providers %lu\n", (U32) session->Interface, visible ? "visible" : "preferred", count );

	ref = info + MBIM_ARRAY_HEADER;

	for ( index = 0; index < count; index++, ref += MBIM_ARRAY_REF_SIZE )
	{
		provider = info + Get32( ref );

		ShowProvider( provider );

		if ( visible )
		{
			ShowCapabilityFlags( "Provider state", Get32( provider + 8 ), states, sizeof( states ) / sizeof( *states ) );
		}
	}

	return ( TRUE );
}

// --

static BOOL
VisibleProviders( struct Session *session, U8 *buffer )
{
	U8 action[4];
	U32 length;
	U32 status;

	status = 0;

	Put32( action, MBIM_VISIBLE_FULL_SCAN );

	length = ServiceCommand( session, buffer, BasicConnect, MBIM_CID_VISIBLE_PROVIDERS, 0, action, sizeof( action ), &status );

	if ( status )
	{
		FPrintf( ErrorOutput(), "MBIM visible-provider scan returned status $%08lx.\n", status );

		return ( FALSE );
	}

	return ( ShowProviders( session, buffer, length, TRUE ) );
}

// --

static BOOL
ValidDeviceServices( const U8 *info, U32 size, U32 count )
{
	const U8 *ref;
	const U8 *other;
	U32 floor;
	U32 index;
	U32 prior;
	U32 offset;
	U32 length;
	U32 prior_offset;
	U32 prior_length;
	BOOL basic;

	if ( ( ! count ) || ( count > ( size - MBIM_DEVICE_SERVICES_HEADER ) / MBIM_DEVICE_SERVICE_REF_SIZE ) )
	{
		return ( FALSE );
	}

	floor = MBIM_DEVICE_SERVICES_HEADER + count * MBIM_DEVICE_SERVICE_REF_SIZE;
	ref = info + MBIM_DEVICE_SERVICES_HEADER;
	basic = FALSE;

	for ( index = 0; index < count; index++, ref += MBIM_DEVICE_SERVICE_REF_SIZE )
	{
		offset = Get32( ref );

		length = Get32( ref + 4 );

		if ( ( offset < floor ) || ( offset > size ) || ( offset & 3 ) ||
			( length < MBIM_DEVICE_SERVICE_SIZE ) || ( length > size - offset ) || ( length & 3 ) )
		{
			return ( FALSE );
		}

		if ( Get32( info + offset + 24 ) != ( length - MBIM_DEVICE_SERVICE_SIZE ) / 4 )
		{
			return ( FALSE );
		}

		other = info + MBIM_DEVICE_SERVICES_HEADER;

		for ( prior = 0; prior < index; prior++, other += MBIM_DEVICE_SERVICE_REF_SIZE )
		{
			prior_offset = Get32( other );

			prior_length = Get32( other + 4 );

			if ( ( offset < prior_offset + prior_length ) && ( prior_offset < offset + length ) )
			{
				return ( FALSE );
			}
		}

		if ( ! memcmp( info + offset, BasicConnect, sizeof( BasicConnect ) ) )
		{
			basic = TRUE;
		}
	}

	return ( basic );
}

// --

static void
FormatUUID( const U8 *uuid, char *text )
{
	static const char hex[] = "0123456789abcdef";

	U32 byte;

	for ( byte = 0; byte < MBIM_UUID_SIZE; byte++ )
	{
		if ( ( byte == 4 ) || ( byte == 6 ) || ( byte == 8 ) || ( byte == 10 ) )
		{
			*text++ = '-';
		}

		*text++ = hex[uuid[byte] >> 4];
		*text++ = hex[uuid[byte] & 15];
	}

	*text = 0;
}

// --

static BOOL
ShowDeviceServices( struct Session *session, const U8 *buffer, U32 length )
{
	char uuid[MBIM_UUID_TEXT_SIZE];
	const U8 *info;
	const U8 *ref;
	const U8 *service;
	U32 size;
	U32 count;
	U32 index;
	U32 cids;
	U32 cid;

	if ( length < MBIM_COMMAND_HEADER + MBIM_DEVICE_SERVICES_HEADER )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	if ( size != length - MBIM_COMMAND_HEADER )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	count = Get32( info );

	if ( ! ValidDeviceServices( info, size, count ) )
	{
		return ( FALSE );
	}

	printf( "MBIM interface %u, %u device service(s), max DSS sessions %u\n",
		(unsigned) session->Interface, (unsigned) count, (unsigned) Get32( info + 4 ) );

	ref = info + MBIM_DEVICE_SERVICES_HEADER;

	for ( index = 0; index < count; index++, ref += MBIM_DEVICE_SERVICE_REF_SIZE )
	{
		service = info + Get32( ref );

		FormatUUID( service, uuid );

		printf( "%s  DSS payload 0x%08X, max instances %u\n",
			uuid, (unsigned) Get32( service + 16 ), (unsigned) Get32( service + 20 ) );

		cids = Get32( service + 24 );

		fputs( "  CIDs", stdout );

		for ( cid = 0; cid < cids; cid++ )
		{
			printf( " %u", (unsigned) Get32( service + MBIM_DEVICE_SERVICE_SIZE + cid * 4 ) );
		}

		putchar( '\n' );
	}

	return ( TRUE );
}

// --

static BOOL
ValidContext( const U8 *info, U32 size )
{
	U32 offsets[3];
	U32 lengths[3];
	U32 index;
	U32 prior;

	if ( size < MBIM_CONTEXT_SIZE )
	{
		return ( FALSE );
	}

	// Access string, user name, and password are relative to this context.
	for ( index = 0; index < 3; index++ )
	{
		offsets[index] = Get32( info + 20 + index * 8 );

		lengths[index] = Get32( info + 24 + index * 8 );

		if ( ! ValidInfoString( offsets[index], lengths[index], size, MBIM_CONTEXT_SIZE ) )
		{
			return ( FALSE );
		}

		for ( prior = 0; prior < index; prior++ )
		{
			if ( ( lengths[index] ) && ( lengths[prior] ) &&
				( offsets[index] < offsets[prior] + lengths[prior] ) &&
				( offsets[prior] < offsets[index] + lengths[index] ) )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

static BOOL
ShowProvisionedContexts( struct Session *session, const U8 *buffer, U32 length )
{
	char uuid[MBIM_UUID_TEXT_SIZE];
	const U8 *info;
	const U8 *context;
	const U8 *ref;
	U32 size;
	U32 count;
	U32 index;

	if ( length < MBIM_COMMAND_HEADER + MBIM_ARRAY_HEADER )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	if ( size != length - MBIM_COMMAND_HEADER )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	count = Get32( info );

	if ( ! ValidRefList( info, size, count, MBIM_ARRAY_HEADER, MBIM_CONTEXT_SIZE, ValidContext ) )
	{
		return ( FALSE );
	}

	Printf( "MBIM interface %lu, %lu provisioned context(s)\n", (U32) session->Interface, count );

	ref = info + MBIM_ARRAY_HEADER;

	for ( index = 0; index < count; index++, ref += MBIM_ARRAY_REF_SIZE )
	{
		context = info + Get32( ref );

		FormatUUID( context + 4, uuid );

		Printf( "  Context ID %lu, type %s\n", Get32( context ), uuid );

		ShowInfoString( "    APN / access string", context + Get32( context + 20 ), Get32( context + 24 ) );
	}

	return ( TRUE );
}

// --

static BOOL
ValidPacketFilter( const U8 *filter, U32 size )
{
	U32 length;
	U32 pattern;
	U32 mask;

	if ( size < MBIM_PACKET_FILTER_HEADER )
	{
		return ( FALSE );
	}

	length = Get32( filter );

	pattern = Get32( filter + 4 );

	mask = Get32( filter + 8 );

	return ( ( length ) && ( length <= MBIM_PACKET_FILTER_MAX ) &&
		( pattern >= MBIM_PACKET_FILTER_HEADER ) && ( mask >= MBIM_PACKET_FILTER_HEADER ) &&
		( ! ( ( pattern | mask ) & 3 ) ) && ( pattern <= size ) && ( mask <= size ) &&
		( length <= size - pattern ) && ( length <= size - mask ) &&
		( ( pattern + length <= mask ) || ( mask + length <= pattern ) ) );
}

// --

static void
PrintFilterBytes( const char *label, const U8 *data, U32 length )
{
	U32 index;

	fputs( label, stdout );

	for ( index = 0; index < length; index++ )
	{
		printf( " %02X", (unsigned) data[index] );
	}

	putchar( '\n' );
}

// --

static BOOL
PacketFilters( struct Session *session, U8 *buffer, U32 session_id )
{
	U8 query[MBIM_PACKET_FILTERS_HEADER];
	const U8 *info;
	const U8 *ref;
	const U8 *filter;
	U32 length;
	U32 size;
	U32 count;
	U32 index;

	Put32( query, session_id );

	Put32( query + 4, 0 );

	length = ServiceCommand( session, buffer, BasicConnect, MBIM_CID_IP_PACKET_FILTERS, 0, query, sizeof( query ), NULL );

	if ( length < MBIM_COMMAND_HEADER + MBIM_PACKET_FILTERS_HEADER )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	info = buffer + MBIM_COMMAND_HEADER;

	count = Get32( info + 4 );

	if ( ( size != length - MBIM_COMMAND_HEADER ) || ( Get32( info ) != session_id ) ||
		( ! ValidRefList( info, size, count, MBIM_PACKET_FILTERS_HEADER, MBIM_PACKET_FILTER_HEADER, ValidPacketFilter ) ) )
	{
		return ( FALSE );
	}

	printf( "MBIM session %u, %u packet filter(s)\n", (unsigned) session_id, (unsigned) count );

	ref = info + MBIM_PACKET_FILTERS_HEADER;

	for ( index = 0; index < count; index++, ref += MBIM_ARRAY_REF_SIZE )
	{
		filter = info + Get32( ref );

		length = Get32( filter );

		printf( "  Filter %u\n", (unsigned) index + 1 );

		PrintFilterBytes( "    Pattern", filter + Get32( filter + 4 ), length );

		PrintFilterBytes( "    Mask", filter + Get32( filter + 8 ), length );
	}

	return ( TRUE );
}

// --

static BOOL
ShowSMSConfiguration( struct Session *session, const U8 *buffer, U32 length )
{
	const U8 *info;

	U32 size;
	U32 state;
	U32 format;

	if ( length < MBIM_COMMAND_HEADER + MBIM_SMS_CONFIGURATION_SIZE )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );

	if ( size != length - MBIM_COMMAND_HEADER )
	{
		return ( FALSE );
	}

	info = buffer + MBIM_COMMAND_HEADER;

	if ( ! ValidInfoString( Get32( info + 16 ), Get32( info + 20 ), size, MBIM_SMS_CONFIGURATION_SIZE ) )
	{
		return ( FALSE );
	}

	state = Get32( info );

	format = Get32( info + 4 );

	Printf( "MBIM interface %lu, SMS storage %s (%lu), format %s (%lu)\n", (U32) session->Interface,
		state == 0 ? "not initialized" : state == 1 ? "initialized" : "unknown", state,
		format == 0 ? "PDU" : format == 1 ? "CDMA" : "unknown", format );

	Printf( "Maximum stored messages %lu\n", Get32( info + 8 ) );

	if ( format == 1 )
	{
		Printf( "Maximum CDMA short-message size %lu bytes\n", Get32( info + 12 ) );
	}

	return ( TRUE );
}

// --

enum IPRegionType
{
	IP_ADDRESSES,
	IP_GATEWAY,
	IP_DNS,
	IP_REGION_COUNT
};

struct IPRegion
{
	U32 Offset;
	U32 Size;
};

// --

static BOOL
IPOverlap( const struct IPRegion *first, const struct IPRegion *second )
{
	return ( ( first->Size ) && ( second->Size ) &&
		( first->Offset < second->Offset + second->Size ) && ( second->Offset < first->Offset + first->Size ) );
}

// --

static BOOL
ReadIPRegions( const U8 *info, U32 size, BOOL ipv6, U32 flags, struct IPRegion *regions )
{
	U32 offsets[IP_REGION_COUNT];
	U32 counts[IP_REGION_COUNT];
	U32 strides[IP_REGION_COUNT];
	U32 offset;
	U32 shift;
	U32 idx;
	U32 prior;

	shift = ipv6 ? 4 : 0;
	counts[IP_GATEWAY] = 1;
	strides[IP_GATEWAY] = ipv6 ? 16 : 4;
	strides[IP_ADDRESSES] = strides[IP_GATEWAY] + 4;
	strides[IP_DNS] = strides[IP_GATEWAY];

	offsets[IP_ADDRESSES] = Get32( info + 16 + 2 * shift );

	offsets[IP_GATEWAY] = Get32( info + 28 + shift );

	offsets[IP_DNS] = Get32( info + 40 + 2 * shift );

	counts[IP_ADDRESSES] = Get32( info + 12 + 2 * shift );

	counts[IP_DNS] = Get32( info + 36 + 2 * shift );

	memset( regions, 0, IP_REGION_COUNT * sizeof( *regions ) );

	for ( idx = 0; idx < IP_REGION_COUNT; idx++ )
	{
		if ( ! ( flags & ( 1U << idx ) ) )
		{
			continue;
		}

		offset = offsets[idx];

		if ( ( ! counts[idx] ) || ( offset < MBIM_IP_INFO_SIZE ) || ( offset > size ) ||
			( offset & 3 ) || ( counts[idx] > ( size - offset ) / strides[idx] ) )
		{
			return ( FALSE );
		}

		regions[idx].Offset = offset;
		regions[idx].Size = counts[idx] * strides[idx];

		for ( prior = 0; prior < idx; prior++ )
		{
			if ( IPOverlap( &regions[idx], &regions[prior] ) )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

static void
PrintIP( const char *label, const U8 *address, BOOL ipv6 )
{
	U32 idx;
	U32 word;

	if ( ipv6 )
	{
		Printf( "%s ", label );

		for ( idx = 0; idx < 16; idx += 2 )
		{
			word = ( (U32) address[idx] << 8 ) | address[idx + 1];

			Printf( idx ? ":%lx" : "%lx", word );
		}
	}
	else
	{
		Printf( "%s %lu.%lu.%lu.%lu", label, (U32) address[0], (U32) address[1],
			(U32) address[2], (U32) address[3] );
	}
}

// --

static BOOL
ShowIPConfiguration( struct Session *session, const U8 *buffer, U32 length, BOOL ipv6 )
{
	struct IPRegion regions[IP_REGION_COUNT];
	struct IPRegion ipv4[IP_REGION_COUNT];

	const U8 *info;
	const U8 *address;
	const char *family;
	U32 size;
	U32 flags;
	U32 shift;
	U32 address_size;
	U32 stride;
	U32 offset;
	U32 idx;
	U32 prior;

	if ( length < MBIM_COMMAND_HEADER + MBIM_IP_INFO_SIZE )
	{
		return ( FALSE );
	}

	size = Get32( buffer + 44 );
	info = buffer + MBIM_COMMAND_HEADER;

	if ( ( size != length - MBIM_COMMAND_HEADER ) || ( Get32( info ) ) )
	{
		return ( FALSE );
	}

	shift = ipv6 ? 4 : 0;
	family = ipv6 ? "IPv6" : "IPv4";
	address_size = ipv6 ? 16 : 4;
	stride = address_size + 4;

	flags = Get32( info + 4 + shift );

	if ( ! ReadIPRegions( info, size, ipv6, flags, regions ) )
	{
		return ( FALSE );
	}

	if ( ( ipv6 ) && ( flags & 7 ) )
	{
		if ( ! ReadIPRegions( info, size, FALSE, Get32( info + 4 ), ipv4 ) )
		{
			return ( FALSE );
		}

		for ( idx = 0; idx < IP_REGION_COUNT; idx++ )
		{
			for ( prior = 0; prior < IP_REGION_COUNT; prior++ )
			{
				if ( IPOverlap( &regions[idx], &ipv4[prior] ) )
				{
					return ( FALSE );
				}
			}
		}
	}

	for ( offset = 0; offset < regions[IP_ADDRESSES].Size; offset += stride )
	{
		if ( Get32( info + regions[IP_ADDRESSES].Offset + offset ) > address_size * 8 )
		{
			return ( FALSE );
		}
	}

	Printf( "MBIM interface %lu, %s session 0\n", (U32) session->Interface, family );

	for ( offset = 0; offset < regions[IP_ADDRESSES].Size; offset += stride )
	{
		address = info + regions[IP_ADDRESSES].Offset + offset;

		PrintIP( "Address", address + 4, ipv6 );

		Printf( "/%lu\n", Get32( address ) );
	}

	if ( regions[IP_GATEWAY].Size )
	{
		PrintIP( "Gateway", info + regions[IP_GATEWAY].Offset, ipv6 );

		Printf( "\n" );
	}

	for ( offset = 0; offset < regions[IP_DNS].Size; offset += address_size )
	{
		PrintIP( "DNS", info + regions[IP_DNS].Offset + offset, ipv6 );

		Printf( "\n" );
	}

	if ( flags & 8 )
	{
		Printf( "MTU %lu bytes\n", Get32( info + 52 + shift ) );
	}

	if ( ! ( flags & 15 ) )
	{
		Printf( "%s configuration unavailable.\n", family );
	}

	return ( TRUE );
}

// --

static BOOL
IPProbe( struct Session *session, U8 *buffer, BOOL ipv6 )
{
	U8 request[MBIM_IP_INFO_SIZE];
	const char *family;
	U32 length;
	U32 status;

	family = ipv6 ? "IPv6" : "IPv4";

	memset( request, 0, sizeof( request ) );

	length = ServiceCommand( session, buffer, BasicConnect, MBIM_CID_IP_CONFIGURATION, 0,
		request, sizeof( request ), &status );

	if ( ! length )
	{
		return ( FALSE );
	}

	if ( status == MBIM_STATUS_CONTEXT_NOT_ACTIVATED )
	{
		Printf( "MBIM interface %lu, %s session 0 is inactive.\n", (U32) session->Interface, family );

		return ( TRUE );
	}

	if ( status )
	{
		FPrintf( ErrorOutput(), "%s configuration query failed with MBIM status %lu.\n", family, status );

		return ( FALSE );
	}

	return ( ShowIPConfiguration( session, buffer, length, ipv6 ) );
}

// --

static BOOL
ShowProbe( struct Session *session, U8 *buffer, enum MBIMProbeMode mode, U32 session_id )
{
	U32 length;

	switch ( mode )
	{
		case MBIM_PROBE_RADIO:
		case MBIM_PROBE_RADIO_ON:
		case MBIM_PROBE_RADIO_OFF:
			return ( RadioProbe( session, buffer, mode ) );

		case MBIM_PROBE_SIGNAL:
			length = BasicQuery( session, buffer, MBIM_CID_SIGNAL_STATE );

			return ( ShowSignalState( session, buffer, length ) );

		case MBIM_PROBE_PACKET_SERVICE:
			length = BasicQuery( session, buffer, MBIM_CID_PACKET_SERVICE );

			return ( ShowPacketService( session, buffer, length ) );

		case MBIM_PROBE_PACKET_STATISTICS:
			length = BasicQuery( session, buffer, MBIM_CID_PACKET_STATISTICS );

			return ( ShowPacketStatistics( session, buffer, length ) );

		case MBIM_PROBE_SUBSCRIBER_READY:
			length = BasicQuery( session, buffer, MBIM_CID_SUBSCRIBER_READY );

			return ( ShowSubscriberReady( session, buffer, length ) );

		case MBIM_PROBE_UNLOCK_PIN:
			return ( MBIM_UnlockPIN( session, buffer ) );

		case MBIM_PROBE_PIN:
			length = MBIM_PinCommand( session, buffer, NULL, 0, NULL );

			return ( ShowPinState( session, buffer, length ) );

		case MBIM_PROBE_REGISTER:
			length = BasicQuery( session, buffer, MBIM_CID_REGISTER_STATE );

			return ( ShowRegisterState( session, buffer, length ) );

		case MBIM_PROBE_PIN_LIST:
			length = BasicQuery( session, buffer, MBIM_CID_PIN_LIST );

			return ( ShowPinList( session, buffer, length ) );

		case MBIM_PROBE_HOME_PROVIDER:
			length = BasicQuery( session, buffer, MBIM_CID_HOME_PROVIDER );

			return ( ShowHomeProvider( session, buffer, length ) );

		case MBIM_PROBE_DEVICE_SERVICES:
			length = BasicQuery( session, buffer, MBIM_CID_DEVICE_SERVICES );

			return ( ShowDeviceServices( session, buffer, length ) );

		case MBIM_PROBE_PREFERRED_PROVIDERS:
			length = BasicQuery( session, buffer, MBIM_CID_PREFERRED_PROVIDERS );

			return ( ShowProviders( session, buffer, length, FALSE ) );

		case MBIM_PROBE_VISIBLE_PROVIDERS:
			return ( VisibleProviders( session, buffer ) );

		case MBIM_PROBE_PACKET_FILTERS:
			return ( PacketFilters( session, buffer, session_id ) );

		case MBIM_PROBE_PROVISIONED_CONTEXTS:
			length = BasicQuery( session, buffer, MBIM_CID_PROVISIONED_CONTEXTS );

			return ( ShowProvisionedContexts( session, buffer, length ) );

		case MBIM_PROBE_SMS_CONFIGURATION:
			length = ServiceCommand( session, buffer, SMSService, MBIM_CID_SMS_CONFIGURATION, 0, NULL, 0, NULL );

			return ( ShowSMSConfiguration( session, buffer, length ) );

		case MBIM_PROBE_IPV4_CONFIGURATION:
			return ( IPProbe( session, buffer, FALSE ) );

		case MBIM_PROBE_IPV6_CONFIGURATION:
			return ( IPProbe( session, buffer, TRUE ) );

		default:
			length = BasicQuery( session, buffer, MBIM_CID_DEVICE_CAPS );

			return ( ShowCapabilities( session, buffer, length ) );
	}
}

// --

S32
MBIM_Probe( struct USB2_Interface *ifc, U16 size, U8 alternate, enum MBIMProbeMode mode, U32 session_id )
{
	struct Session session;
	struct USB2_Interface *live;
	struct Message *msg;
	struct TimeRequest *timer;
	struct MsgPort *port;

	U8 request[16];
	U8 *buffer;
	U8 previous;
	U32 transaction;
	U32 open_length;
	BOOL open_sent;
	BOOL opened;
	S32 result;

	memset( &session, 0, sizeof( session ) );

	session.Interface = ifc->IFC_Num;
	session.Size = size;
	session.Transaction = 1;
	live = NULL;
	previous = alternate;
	result = RETURN_FAIL;

	if ( ( size < MBIM_CONTROL_MIN ) || ( size > MBIM_CONTROL_MAX ) )
	{
		return ( result );
	}

	buffer = AllocVecTags( MBIM_LOGICAL_BUFFER + session.Size, TAG_END );

	if ( ! buffer )
	{
		return ( result );
	}

	session.Fragment = buffer + MBIM_LOGICAL_BUFFER;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto free_buffer;
	}

	timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! timer )
	{
		goto free_port;
	}

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, (PTR) timer, 0 ) )
	{
		goto free_timer;
	}

	session.Timer = timer;

	session.Clock = (PTR) GetInterface( (PTR) timer->Request.io_Device, "main", 1, NULL );

	if ( ! session.Clock )
	{
		goto close_timer;
	}

	session.Registration = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2MBIM", TAG_END );

	if ( session.Registration )
	{
		if ( alternate )
		{
			if ( ! MBIM_GetAlternate( &session, &previous ) )
			{
				FPrintf( ErrorOutput(), "Could not read the current modem control alternate setting.\n" );

				goto unregister;
			}

			live = USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &ifc->FKT_ID,
				USB2Tag_Find_InterfaceNumber, ifc->IFC_Num, USB2Tag_Find_SeeClaimed, TRUE, TAG_END );

			if ( ( ! live ) || ( live->IFC_ID != ifc->IFC_ID ) ||
				( ( previous != alternate ) && ( ! USB2_Ifc_SetAlt( session.Registration, live, alternate ) ) ) )
			{
				FPrintf( ErrorOutput(), "Could not select the modem's MBIM control alternate setting.\n" );

				goto unregister;
			}
		}

		session.Notify = USB2_EPRes_ObtainTags( session.Registration, USB2Tag_EPRes_InterfaceNr, session.Interface,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_In, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
			USB2Tag_EPRes_AllowShortPackets, TRUE, USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

		if ( session.Notify )
		{
			Put32( request + 12, session.Size );

			open_sent = MBIM_Exchange( &session, request, MBIM_OPEN, sizeof( request ), session.Transaction );
			open_length = open_sent ? MBIM_Response( &session, buffer, 0x80000001U, session.Transaction, FALSE ) : 0;
			opened = ( open_length == 16 ) && ( ! Get32( buffer + 12 ) );

			if ( ( opened ) && ( ShowProbe( &session, buffer, mode, session_id ) ) )
			{
				result = RETURN_OK;
			}

			if ( ( open_sent ) && ( ( opened ) || ( ! open_length ) ) )
			{
				transaction = ++session.Transaction;

				if ( ( ! MBIM_Exchange( &session, request, MBIM_CLOSE, 12, transaction ) ) ||
					( MBIM_Response( &session, buffer, 0x80000002U, transaction, FALSE ) < 16 ) || ( Get32( buffer + 12 ) ) )
				{
					FPrintf( ErrorOutput(), "Could not confirm closure of the MBIM control session.\n" );

					result = RETURN_FAIL;
				}
			}

			USB2_EPRes_Release( session.Notify );
		}

		if ( ( previous != alternate ) && ( ! USB2_Ifc_SetAlt( session.Registration, live, previous ) ) )
		{
			FPrintf( ErrorOutput(), "Could not restore the previous modem control alternate setting.\n" );

			result = RETURN_FAIL;
		}

unregister:
		while( ( msg = GetMsg( session.Registration->Stack_MsgPort ) ) )
		{
			ReplyMsg( msg );
		}

		USB2_Reg_Unregister( session.Registration );
	}

	DropInterface( (PTR) session.Clock );

close_timer:
	CloseDevice( (PTR) timer );

free_timer:
	FreeSysObject( ASOT_IOREQUEST, timer );

free_port:
	FreeSysObject( ASOT_PORT, port );

free_buffer:
	FreeVec( buffer );

	return ( result );
}

// --
