
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "MCTP.h"

#include <proto/dos.h>
#include <time.h>

// --

#define MCTP_POOL_STATUS 0x03
#define MCTP_VERSION_SIZE 4U
#define MCTP_RATE_LIMIT_SIZE 28U
#define MCTP_VENDOR_PCI 0
#define MCTP_VENDOR_IANA 1
#define MCTP_VENDOR_LAST 0xff
#define MCTP_ROUTING_ENTRY_SIZE 6U
// DSP0236 section 11.6 limits the control packet payload to 64 bytes.
#define MCTP_CONTROL_RESPONSE_MAX ( 64U - 3 )

struct MCTPControl
{
	S32 Spanning;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	U8 Owner;
	U8 Selector;
	U8 Instance;
	U8 Tag;
	U8 Response[MCTP_CONTROL_RESPONSE_MAX];
};

// --

U64
Legacy_MCTPNow( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 + 1 );
}

// --

S32
Legacy_MCTPIsNotify( const U8 *packet, U8 owner )
{
	return ( ( packet[3] == MCTP_CONTROL_HEADER ) &&
		( ( ! packet[5] ) || ( packet[5] == owner ) ) &&
		( packet[6] != MCTP_BROADCAST ) &&
		( ( ! packet[6] ) || ( packet[6] >= MCTP_EID_MIN ) ) &&
		( ( packet[7] & ( MCTP_SINGLE | MCTP_TAG_OWNER ) ) == ( MCTP_SINGLE | MCTP_TAG_OWNER ) ) &&
		( ! packet[8] ) && ( ( packet[9] & ( MCTP_REQUEST | MCTP_DATAGRAM ) ) == MCTP_REQUEST ) &&
		( packet[10] == MCTP_NOTIFY ) );
}

// --

void
Legacy_MCTPNotifyReply( U8 *reply, const U8 *packet, U8 owner )
{
	Legacy_MCTPFrameHeader( reply, MCTP_CONTROL_HEADER + 1 );

	reply[4] = 1;
	reply[5] = packet[6];
	reply[6] = owner;
	reply[7] = MCTP_SINGLE | ( packet[7] & MCTP_TAG_MASK );
	reply[8] = 0;
	reply[9] = packet[9] & MCTP_INSTANCE_MASK;
	reply[10] = MCTP_NOTIFY;
	reply[11] = 0;
}

// --

static S32
AcknowledgeNotify( const struct MCTPControl *control, const U8 *packet, U32 timeout )
{
	U8 reply[MCTP_CONTROL_HEADER + 1];

	Legacy_MCTPNotifyReply( reply, packet, control->Owner );

	return ( Legacy_MCTPWrite( control->Out, reply, sizeof( reply ), timeout, control->Spanning ) == sizeof( reply ) );
}

// --

U8
Legacy_MCTPRequest( U8 *packet, U8 owner, U8 command, U8 destination, U8 endpoint, U8 instance, U8 tag )
{
	U8 size;

	size = MCTP_CONTROL_HEADER;

	if ( command == MCTP_SET_EID )
	{
		size += 2;
	}
	else if ( ( command == MCTP_GET_VERSION ) || ( command == MCTP_GET_VENDOR_SUPPORT ) || ( command == MCTP_GET_ROUTING_TABLE ) )
	{
		size++;
	}

	Legacy_MCTPFrameHeader( packet, size );

	packet[4] = 1;
	packet[5] = destination;
	packet[6] = owner;
	packet[7] = MCTP_SINGLE | MCTP_TAG_OWNER | tag;
	packet[8] = 0;
	packet[9] = MCTP_REQUEST | instance;
	packet[10] = command;

	if ( command == MCTP_SET_EID )
	{
		packet[11] = 0; // Set EID without forcing assignment
		packet[12] = endpoint;
	}
	else if ( ( command == MCTP_GET_VERSION ) || ( command == MCTP_GET_VENDOR_SUPPORT ) || ( command == MCTP_GET_ROUTING_TABLE ) )
	{
		packet[11] = command == MCTP_GET_VERSION ? MCTP_BASE_VERSION : 0;
	}

	return ( size );
}

// --

static S32
ValidTypeList( const U8 *data, U32 length )
{
	U32 idx;

	// Completion, count, then the non-control message types.
	if ( ( length < 2 ) || ( data[1] != length - 2 ) )
	{
		return ( FALSE );
	}

	for ( idx = 2; idx < length; idx++ )
	{
		if ( data[idx] > 0x7f )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
ValidVersionBCD( U8 value )
{
	return ( ( ( value & 15 ) <= 9 ) && ( ( value <= 0x99 ) || ( value >= 0xf0 ) ) );
}

// --

static S32
ValidVersionList( const U8 *data, U32 length )
{
	const U8 *version;
	U32 idx;

	if ( ( length < 2 ) || ( ! data[1] ) || ( length != 2 + data[1] * MCTP_VERSION_SIZE ) )
	{
		return ( FALSE );
	}

	for ( idx = 2; idx < length; idx += MCTP_VERSION_SIZE )
	{
		version = data + idx;

		if ( ( ! ValidVersionBCD( version[0] ) ) || ( ! ValidVersionBCD( version[1] ) ) ||
			( ( version[2] != 0xff ) && ( ! ValidVersionBCD( version[2] ) ) ) ||
			( ( version[3] ) && ( ! ( ( ( version[3] >= 'a' ) && ( version[3] <= 'z' ) ) ||
				( ( version[3] >= 'A' ) && ( version[3] <= 'Z' ) ) ) ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
ValidRoutingTable( const U8 *data, U32 length )
{
	U32 entry;
	U32 offset;
	U32 size;

	if ( length < 3 )
	{
		return ( FALSE );
	}

	offset = 3;

	for ( entry = 0; entry < data[2]; entry++ )
	{
		if ( length - offset < MCTP_ROUTING_ENTRY_SIZE )
		{
			return ( FALSE );
		}

		size = MCTP_ROUTING_ENTRY_SIZE + data[offset + 5];

		if ( size > length - offset )
		{
			return ( FALSE );
		}

		offset += size;
	}

	return ( offset == length );
}

// --

static S32
ValidResponse( U8 command, const U8 *data, U32 length, U8 expected )
{
	switch ( command )
	{
		case MCTP_GET_TYPES:
			return ( ValidTypeList( data, length ) );

		case MCTP_GET_VERSION:
			return ( ValidVersionList( data, length ) );

		case MCTP_GET_VENDOR_SUPPORT:
			return ( ( ( length == 7 ) && ( data[2] == MCTP_VENDOR_PCI ) && ( ( data[3] != 0xff ) || ( data[4] != 0xff ) ) ) ||
				( ( length == 9 ) && ( data[2] == MCTP_VENDOR_IANA ) ) );

		case MCTP_GET_ROUTING_TABLE:
			return ( ValidRoutingTable( data, length ) );

		default:
			return ( length == expected );
	}
}

// --

static S32
WaitResponse( struct MCTPControl *control, U8 command, U8 destination, U8 endpoint, U8 length, U64 deadline )
{
	U8 *data;
	S32 legacy;
	const U8 *packet;
	U64 now;
	U32 offset;
	U32 size;
	U32 response_length;
	U32 timeout;
	S32 actual;
	S32 found;
	S32 assigned_query;

	assigned_query = ( command == MCTP_GET_UUID ) || ( command == MCTP_GET_NETWORK_ID ) || ( command == MCTP_GET_TYPES ) ||
		( command == MCTP_GET_VERSION ) || ( command == MCTP_QUERY_RATE_LIMIT ) || ( command == MCTP_GET_VENDOR_SUPPORT ) ||
		( command == MCTP_GET_ROUTING_TABLE ) || ( command == MCTP_QUERY_RECOVERY ) || ( command == MCTP_RECOVER );

	while ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		now = Legacy_MCTPNow();

		if ( ! now )
		{
			return ( -1 );
		}

		if ( now >= deadline )
		{
			return ( 0 );
		}

		actual = Legacy_MCTPRead( control->In, &data, deadline, control->Spanning );

		if ( actual < 0 )
		{
			return ( actual == -2 ? 0 : -1 );
		}

		if ( ! actual )
		{
			free( data );
			continue;
		}

		if ( ! Legacy_MCTPValidFrames( data, actual, control->Spanning, &legacy ) )
		{
			free( data );

			return ( -1 );
		}

		found = 0;

		for ( offset = 0; offset < (U32) actual; offset += size )
		{
			packet = data + offset;
			size = Legacy_MCTPFrameLength( packet, legacy );

			if ( ( size < MCTP_CONTROL_HEADER ) || ( size > MCTP_USB_HEADER + 4 + 64 ) || ( ( packet[7] & MCTP_SINGLE ) != MCTP_SINGLE ) || ( packet[8] ) ||
				( packet[6] == control->Owner ) || ( packet[6] == MCTP_BROADCAST ) || ( ( packet[6] ) && ( packet[6] < MCTP_EID_MIN ) ) )
			{
				continue;
			}

			if ( ( command != MCTP_GET_EID ) && ( ! assigned_query ) &&
				( Legacy_MCTPIsNotify( packet, control->Owner ) ) )
			{
				now = Legacy_MCTPNow();

				if ( ! now )
				{
					free( data );

					return ( -1 );
				}

				if ( now >= deadline )
				{
					free( data );

					return ( found );
				}

				timeout = deadline - now;

				if ( ! AcknowledgeNotify( control, packet, timeout < MCTP_MT3 ? timeout : MCTP_MT3 ) )
				{
					free( data );

					return ( -1 );
				}
			}
			else if ( ( ! found ) && ( packet[5] == control->Owner ) &&
				( ( packet[7] & ( MCTP_TAG_OWNER | MCTP_TAG_MASK ) ) == control->Tag ) &&
				( ( packet[9] & ( MCTP_REQUEST | MCTP_DATAGRAM | MCTP_INSTANCE_MASK ) ) == control->Instance ) &&
				( packet[10] == command ) &&
				( ( ! assigned_query ) || ( packet[6] == endpoint ) ) &&
				( ( command != MCTP_GET_EID ) || ( ! endpoint ) || ( packet[6] == endpoint ) ) )
			{
				response_length = size - MCTP_CONTROL_HEADER;

				if ( ( ! response_length ) || ( response_length > sizeof( control->Response ) ) )
				{
					free( data );

					return ( -1 );
				}

				if ( packet[11] )
				{
					fprintf( stderr, "MCTP control %02X returned completion code %02X.\n",
						(unsigned) command, (unsigned) packet[11] );

					free( data );

					return ( -1 );
				}

				if ( ! ValidResponse( command, packet + MCTP_CONTROL_HEADER, response_length, length ) )
				{
					free( data );

					return ( -1 );
				}

				if ( ( ( command == MCTP_SET_EID ) && ( ! ( packet[12] & MCTP_ASSIGNMENT_STATUS ) ) &&
						( packet[6] != endpoint ) && ( packet[6] != destination ) ) ||
					( ( command == MCTP_GET_EID ) && ( packet[6] != packet[12] ) ) )
				{
					continue;
				}

				memcpy( control->Response, packet + MCTP_CONTROL_HEADER, response_length );

				found = 1;
			}
		}

		free( data );

		if ( found )
		{
			return ( found );
		}
	}

	return ( -1 );
}

// --

// Returns 1 for a matching response, 0 for timeout, and -1 for other failures.
// Retries keep the original message tag and instance ID.
static S32
Request( struct MCTPControl *control, U8 command, U8 destination, U8 endpoint, U8 length, U32 retries )
{
	U8 packet[MCTP_REQUEST_MAX];
	U8 size;
	U64 now;
	U32 attempt;
	S32 result;

	control->Instance = ( control->Instance + 1 ) & MCTP_INSTANCE_MASK;

	// Advance the tag on instance wrap so a vendor walk uses unique pairs.
	if ( ( command != MCTP_GET_VENDOR_SUPPORT ) || ( ! control->Instance ) )
	{
		control->Tag = ( control->Tag + 1 ) & MCTP_TAG_MASK;
	}

	size = Legacy_MCTPRequest( packet, control->Owner, command, destination, endpoint, control->Instance, control->Tag );

	if ( ( command == MCTP_GET_VERSION ) || ( command == MCTP_GET_VENDOR_SUPPORT ) || ( command == MCTP_GET_ROUTING_TABLE ) )
	{
		packet[MCTP_CONTROL_HEADER] = control->Selector;
	}

	if ( ( command == MCTP_QUERY_RECOVERY ) || ( command == MCTP_RECOVER ) )
	{
		packet[11] = 1;
		packet[12] = 1;
		packet[13] = endpoint;
		packet[14] = 0;
		packet[15] = 0;
		packet[16] = 0;
		size = MCTP_CONTROL_HEADER + 6;

		Legacy_MCTPFrameHeader( packet, size );
	}

	for ( attempt = 0; attempt <= retries; attempt++ )
	{
		if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) ||
			( Legacy_MCTPWrite( control->Out, packet, size, MCTP_MT3, control->Spanning ) != size ) )
		{
			return ( -1 );
		}

		now = Legacy_MCTPNow();

		if ( ! now )
		{
			return ( -1 );
		}

		result = WaitResponse( control, command, destination, endpoint, length, now + MCTP_MT2 );

		if ( result )
		{
			return ( result );
		}
	}

	return ( 0 );
}

// --

static S32
ExpectResponse( struct MCTPControl *control, U8 command, U8 destination, U8 endpoint, U8 length )
{
	S32 result;

	result = Request( control, command, destination, endpoint, length, MCTP_RETRIES );

	if ( result != 1 )
	{
		fprintf( stderr, "MCTP control %02X: %s.\n", (unsigned) command,
			result == 0 ? "no response" : "exchange failed" );
	}

	return ( result == 1 );
}

// --

static void
ShowUUID( U8 endpoint, const char *label, const U8 *uuid )
{
	U32 idx;

	printf( "MCTP endpoint ID %u %s ", (unsigned) endpoint, label );

	for ( idx = 0; idx < MCTP_UUID_SIZE; idx++ )
	{
		if ( ( idx == 4 ) || ( idx == 6 ) || ( idx == 8 ) || ( idx == 10 ) )
		{
			putchar( '-' );
		}

		printf( "%02x", (unsigned) uuid[idx] );
	}

	putchar( '\n' );
}

// --

static void
ShowTypeList( U8 endpoint, const U8 *response )
{
	U32 idx;
	S32 present;

	present = FALSE;

	printf( "MCTP endpoint ID %u message types:", (unsigned) endpoint );

	for ( idx = 0; idx < response[1]; idx++ )
	{
		// Some implementations include the control type in the counted list.
		if ( response[2 + idx] )
		{
			printf( " 0x%02X", (unsigned) response[2 + idx] );

			present = TRUE;
		}
	}

	if ( ! present )
	{
		fputs( " none beyond MCTP control", stdout );
	}

	putchar( '\n' );
}

// --

static void
ShowVersionNumber( U8 number )
{
	if ( number >= 0xf0 )
	{
		putchar( '0' + ( number & 15 ) );
	}
	else
	{
		printf( "%02X", (unsigned) number );
	}
}

// --

static void
ShowVersions( U8 endpoint, U8 version_type, const U8 *response )
{
	const U8 *version;
	U32 idx;

	if ( version_type == MCTP_BASE_VERSION )
	{
		printf( "MCTP endpoint ID %u base versions:", (unsigned) endpoint );
	}
	else
	{
		printf( "MCTP endpoint ID %u message type 0x%02X versions:", (unsigned) endpoint, (unsigned) version_type );
	}

	for ( idx = 0; idx < response[1]; idx++ )
	{
		version = response + 2 + idx * MCTP_VERSION_SIZE;

		putchar( ' ' );

		ShowVersionNumber( version[0] );

		putchar( '.' );

		ShowVersionNumber( version[1] );

		if ( version[2] != 0xff )
		{
			putchar( '.' );

			ShowVersionNumber( version[2] );
		}

		if ( version[3] )
		{
			putchar( version[3] );
		}
	}

	putchar( '\n' );
}

// --

static U32
ReadBE24( const U8 *data )
{
	return ( ( (U32) data[0] << 16 ) | ( (U32) data[1] << 8 ) | data[2] );
}

// --

static U32
ReadBE32( const U8 *data )
{
	return ( ( (U32) data[0] << 24 ) | ReadBE24( data + 1 ) );
}

// --

static S32
ShowVendorSupport( struct MCTPControl *control, U8 endpoint )
{
	const U8 *vendor;
	U32 id;
	U32 value;
	U8 next;

	for ( control->Selector = 0; control->Selector < MCTP_VENDOR_LAST; control->Selector++ )
	{
		if ( ! ExpectResponse( control, MCTP_GET_VENDOR_SUPPORT, endpoint, endpoint, 0 ) )
		{
			return ( FALSE );
		}

		next = control->Response[1];

		if ( ( next != MCTP_VENDOR_LAST ) && ( next != control->Selector + 1 ) )
		{
			fputs( "Invalid next MCTP vendor capability selector.\n", stderr );

			return ( FALSE );
		}

		vendor = control->Response + 3;

		if ( control->Response[2] == MCTP_VENDOR_PCI )
		{
			id = ( (U32) vendor[0] << 8 ) | vendor[1];
			value = ( (U32) vendor[2] << 8 ) | vendor[3];

			printf( "MCTP endpoint ID %u, capability %u: PCI vendor 0x%04X, value 0x%04X\n",
				(unsigned) endpoint, (unsigned) control->Selector, (unsigned) id, (unsigned) value );
		}
		else
		{
			id = ReadBE32( vendor );

			value = ( (U32) vendor[4] << 8 ) | vendor[5];

			printf( "MCTP endpoint ID %u, capability %u: IANA enterprise %u, value 0x%04X\n",
				(unsigned) endpoint, (unsigned) control->Selector, (unsigned) id, (unsigned) value );
		}

		if ( next == MCTP_VENDOR_LAST )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static void
ShowRateLimit( U8 endpoint, const U8 *response )
{
	U32 receive_buffer;
	U32 receive_rate;
	U32 max_rate;
	U32 min_rate;
	U32 max_burst;
	U32 current_burst;
	U32 current_rate;
	U8 flags;

	receive_buffer = ReadBE32( response + 1 );

	receive_rate = ReadBE32( response + 5 );

	max_rate = ReadBE32( response + 9 );

	min_rate = ReadBE32( response + 13 );

	max_burst = ReadBE24( response + 17 );

	current_burst = ReadBE24( response + 20 );

	current_rate = ReadBE32( response + 23 );

	flags = response[27];

	printf( "MCTP endpoint ID %u, advisory receive buffer %u bytes\n", (unsigned) endpoint, (unsigned) receive_buffer );

	printf( "Advisory receive rate %u baseline packets/s%s\n", (unsigned) receive_rate,
		receive_rate ? "" : " (no limit requested)" );

	printf( "Transmit capability flags 0x%02X%s\n", (unsigned) flags, ( flags & 1 ) ? "" : " (rate limiting unsupported)" );

	if ( flags & 1 )
	{
		printf( "Transmit limiter applies to %s\n", ( flags & 2 ) ? "non-requested messages" : "all messages" );
	}

	printf( "Transmit supported rate limits: minimum %u%s, maximum %u%s baseline packets/s, maximum burst %u packets\n",
		(unsigned) min_rate, min_rate ? "" : " (cannot throttle)", (unsigned) max_rate,
		max_rate ? "" : " (cannot throttle)", (unsigned) max_burst );

	printf( "Current transmit rate limit %u baseline packets/s%s, burst %u packets\n",
		(unsigned) current_rate, current_rate ? "" : " (inactive)", (unsigned) current_burst );
}

// --

static void
ShowRoutingTable( U8 endpoint, const U8 *response )
{
	const U8 *entry;
	U32 index;
	U32 byte;

	printf( "MCTP endpoint ID %u, %u routing entries\n", (unsigned) endpoint, (unsigned) response[2] );

	entry = response + 3;

	for ( index = 0; index < response[2]; index++ )
	{
		printf( "  EID %u, count %u, type %u, %s, port %u, binding 0x%02X, medium 0x%02X, address",
			(unsigned) entry[1], (unsigned) entry[0], (unsigned) ( entry[2] >> 6 ),
			( entry[2] & 0x20 ) ? "static" : "dynamic", (unsigned) ( entry[2] & 0x1f ),
			(unsigned) entry[3], (unsigned) entry[4] );

		for ( byte = 0; byte < entry[5]; byte++ )
		{
			printf( " %02X", (unsigned) entry[MCTP_ROUTING_ENTRY_SIZE + byte] );
		}

		if ( ! entry[5] )
		{
			fputs( " none", stdout );
		}

		putchar( '\n' );

		entry += MCTP_ROUTING_ENTRY_SIZE + entry[5];
	}

	if ( response[1] == 0xff )
	{
		puts( "End of routing table" );
	}
	else
	{
		printf( "Next handle 0x%02X\n", (unsigned) response[1] );
	}
}

// --

S32
Legacy_MCTPControl( struct USB2_EPResource *in, struct USB2_EPResource *out, U8 owner, U8 endpoint,
	enum MCTPControlMode mode, U8 selector, S32 spanning )
{
	struct MCTPControl control;

	U64 seed;
	U8 pool;
	U8 pool_size;
	U64 ready;
	U64 now;

	seed = Legacy_MCTPNow();

	if ( ! seed )
	{
		return ( FALSE );
	}

	control.Spanning = spanning;
	control.In = in;
	control.Out = out;
	control.Owner = owner;
	control.Selector = selector;
	control.Instance = ( seed ^ ( seed >> 10 ) ) & MCTP_INSTANCE_MASK;
	control.Tag = ( seed >> 7 ) & MCTP_TAG_MASK;

	if ( ( mode == MCTP_CONTROL_UUID ) || ( mode == MCTP_CONTROL_NETWORK_ID ) )
	{
		U8 command;

		command = ( mode == MCTP_CONTROL_UUID ) ? MCTP_GET_UUID : MCTP_GET_NETWORK_ID;

		if ( ! ExpectResponse( &control, command, endpoint, endpoint, 1 + MCTP_UUID_SIZE ) )
		{
			return ( FALSE );
		}

		ShowUUID( endpoint, mode == MCTP_CONTROL_UUID ? "UUID" : "network UUID", control.Response + 1 );

		return ( TRUE );
	}

	if ( mode == MCTP_CONTROL_TYPES )
	{
		if ( ! ExpectResponse( &control, MCTP_GET_TYPES, endpoint, endpoint, 0 ) )
		{
			return ( FALSE );
		}

		ShowTypeList( endpoint, control.Response );

		return ( TRUE );
	}

	if ( mode == MCTP_CONTROL_VERSION )
	{
		if ( ! ExpectResponse( &control, MCTP_GET_VERSION, endpoint, endpoint, 0 ) )
		{
			return ( FALSE );
		}

		ShowVersions( endpoint, selector, control.Response );

		return ( TRUE );
	}

	if ( mode == MCTP_CONTROL_RATE_LIMIT )
	{
		if ( ! ExpectResponse( &control, MCTP_QUERY_RATE_LIMIT, endpoint, endpoint, MCTP_RATE_LIMIT_SIZE ) )
		{
			return ( FALSE );
		}

		ShowRateLimit( endpoint, control.Response );

		return ( TRUE );
	}

	if ( mode == MCTP_CONTROL_VENDOR_SUPPORT )
	{
		return ( ShowVendorSupport( &control, endpoint ) );
	}

	if ( ( mode == MCTP_CONTROL_RECOVERY_ACTIONS ) || ( mode == MCTP_CONTROL_RECOVER ) )
	{
		if ( ( ! ExpectResponse( &control, MCTP_QUERY_RECOVERY, endpoint, endpoint, 2 ) ) ||
			( control.Response[1] > 1 ) )
		{
			return ( FALSE );
		}

		printf( "MCTP endpoint %u transport-level recovery is %s.\n", (unsigned) endpoint,
			control.Response[1] ? "supported" : "unavailable" );

		if ( mode == MCTP_CONTROL_RECOVERY_ACTIONS )
		{
			return ( TRUE );
		}

		return ( ( control.Response[1] ) && ( ExpectResponse( &control, MCTP_RECOVER, endpoint, endpoint, 1 ) ) );
	}

	if ( mode == MCTP_CONTROL_ROUTING_TABLE )
	{
		if ( ! ExpectResponse( &control, MCTP_GET_ROUTING_TABLE, endpoint, endpoint, 0 ) )
		{
			return ( FALSE );
		}

		ShowRoutingTable( endpoint, control.Response );

		return ( TRUE );
	}

	if ( ! endpoint )
	{
		static const char *const roles[] = { "simple endpoint", "bus owner/bridge", "reserved", "reserved" };
		static const char *const eid_types[] = { "dynamic only", "static supported", "static match", "static mismatch" };
		U8 type;

		if ( ! ExpectResponse( &control, MCTP_GET_EID, 0, 0, 4 ) )
		{
			return ( FALSE );
		}

		type = control.Response[2];

		printf( "MCTP endpoint ID %u (type 0x%02X), role %s, EID type %s\n",
			(unsigned) control.Response[1], (unsigned) type, roles[( type >> 4 ) & 3], eid_types[type & 3] );

		return ( TRUE );
	}

	if ( ! ExpectResponse( &control, MCTP_PREPARE, MCTP_BROADCAST, 0, 1 ) )
	{
		return ( FALSE );
	}

	now = Legacy_MCTPNow();

	if ( ! now )
	{
		return ( FALSE );
	}

	ready = now + MCTP_MT2;

	do
	{
		Delay( 1 );

		now = Legacy_MCTPNow();

		if ( ( ! now ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
		{
			return ( FALSE );
		}
	}
	while ( now < ready );

	if ( ! ExpectResponse( &control, MCTP_DISCOVER, MCTP_BROADCAST, 0, 1 ) )
	{
		return ( FALSE );
	}

	if ( ! ExpectResponse( &control, MCTP_SET_EID, 0, endpoint, 4 ) )
	{
		return ( FALSE );
	}

	if ( ( control.Response[1] & MCTP_ASSIGNMENT_STATUS ) || ( control.Response[2] != endpoint ) )
	{
		fputs( "MCTP endpoint rejected the requested endpoint ID.\n", stderr );

		return ( FALSE );
	}

	pool = control.Response[1] & MCTP_POOL_STATUS;
	pool_size = control.Response[3];

	if ( Request( &control, MCTP_DISCOVER, MCTP_BROADCAST, 0, 1, 0 ) != 0 )
	{
		fputs( "The selected MCTP interface still responds to discovery after assignment.\n", stderr );

		return ( FALSE );
	}

	if ( ! ExpectResponse( &control, MCTP_GET_EID, endpoint, endpoint, 4 ) )
	{
		fputs( "MCTP endpoint ID could not be verified after assignment.\n", stderr );

		return ( FALSE );
	}

	printf( "MCTP endpoint ID %u assigned", (unsigned) endpoint );

	if ( pool )
	{
		printf( " (endpoint reports an EID pool of %u)", (unsigned) pool_size );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --
