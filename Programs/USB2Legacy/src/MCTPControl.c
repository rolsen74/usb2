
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

#define MCTP_MT2 300000U // Microseconds
#define MCTP_MT3 100000U
#define MCTP_RETRIES 2
#define MCTP_PREPARE 0x0b
#define MCTP_DISCOVER 0x0c
#define MCTP_NOTIFY 0x0d
#define MCTP_SET_EID 0x01
#define MCTP_GET_EID 0x02
#define MCTP_BROADCAST 0xff
#define MCTP_SINGLE 0xc0
#define MCTP_TAG_OWNER 0x08
#define MCTP_REQUEST 0x80
#define MCTP_DATAGRAM 0x40
#define MCTP_INSTANCE_MASK 0x1f
#define MCTP_TAG_MASK 0x07
#define MCTP_ASSIGNMENT_STATUS 0x30
#define MCTP_POOL_STATUS 0x03
#define MCTP_CONTROL_HEADER 11U

struct MCTPControl
{
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	U8 Owner;
	U8 Instance;
	U8 Tag;
	U8 Response[4];
};

// --

static U64
Now( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 + 1 );
}

// --

static S32
AcknowledgeNotify( const struct MCTPControl *control, const U8 *packet, U32 timeout )
{
	U8 reply[MCTP_CONTROL_HEADER + 1];

	Legacy_MCTPFrameHeader( reply, sizeof( reply ) );

	reply[4] = 1;
	reply[5] = packet[6];
	reply[6] = control->Owner;
	reply[7] = MCTP_SINGLE | ( packet[7] & MCTP_TAG_MASK );
	reply[8] = 0;
	reply[9] = packet[9] & MCTP_INSTANCE_MASK;
	reply[10] = MCTP_NOTIFY;
	reply[11] = 0;

	return ( Legacy_BulkTransferIO( control->Out, reply, sizeof( reply ), FALSE, timeout ) == sizeof( reply ) );
}

// --

static S32
WaitResponse( struct MCTPControl *control, U8 command, U8 endpoint, U8 length, U64 deadline )
{
	struct USB2_IORequest *io;

	U8 data[MCTP_USB_PACKET];
	const U8 *packet;
	U64 now;
	U32 offset;
	U32 size;
	U32 timeout;
	S32 actual;
	S32 found;

	while ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		now = Now();

		if ( ! now )
		{
			return ( -1 );
		}

		if ( now >= deadline )
		{
			return ( 0 );
		}

		actual = Legacy_BulkTransferIO( control->In, data, sizeof( data ), TRUE, deadline - now );

		if ( actual < 0 )
		{
			io = control->In->IORequests[0];

			return ( ( io->io_Error == USB2Err_Host_Timeout ) && ( ! io->io_Actual ) ? 0 : -1 );
		}

		if ( ! actual )
		{
			continue;
		}

		if ( ! Legacy_MCTPValidFrames( data, actual ) )
		{
			return ( -1 );
		}

		found = 0;

		for ( offset = 0; offset < (U32) actual; offset += size )
		{
			packet = data + offset;
			size = packet[3];

			if ( ( size < MCTP_CONTROL_HEADER ) || ( ( packet[7] & MCTP_SINGLE ) != MCTP_SINGLE ) || ( packet[8] ) ||
				( packet[6] == control->Owner ) || ( packet[6] == MCTP_BROADCAST ) || ( ( packet[6] ) && ( packet[6] < MCTP_EID_MIN ) ) )
			{
				continue;
			}

			if ( ( command != MCTP_GET_EID ) && ( size == MCTP_CONTROL_HEADER ) &&
				( ( ! packet[5] ) || ( packet[5] == control->Owner ) ) &&
				( packet[7] & MCTP_TAG_OWNER ) &&
				( ( packet[9] & ( MCTP_REQUEST | MCTP_DATAGRAM ) ) == MCTP_REQUEST ) && ( packet[10] == MCTP_NOTIFY ) )
			{
				now = Now();

				if ( ! now )
				{
					return ( -1 );
				}

				if ( now >= deadline )
				{
					return ( found );
				}

				timeout = deadline - now;

				if ( ! AcknowledgeNotify( control, packet, timeout < MCTP_MT3 ? timeout : MCTP_MT3 ) )
				{
					return ( -1 );
				}
			}
			else if ( ( ! found ) && ( packet[5] == control->Owner ) &&
				( ( packet[7] & ( MCTP_TAG_OWNER | MCTP_TAG_MASK ) ) == control->Tag ) &&
				( ( packet[9] & ( MCTP_REQUEST | MCTP_DATAGRAM | MCTP_INSTANCE_MASK ) ) == control->Instance ) &&
				( packet[10] == command ) &&
				( ( command != MCTP_GET_EID ) || ( ! endpoint ) || ( packet[6] == endpoint ) ) )
			{
				if ( size <= MCTP_CONTROL_HEADER )
				{
					return ( -1 );
				}

				if ( packet[11] )
				{
					fprintf( stderr, "MCTP control %02X returned completion code %02X.\n",
						(unsigned) command, (unsigned) packet[11] );

					return ( -1 );
				}

				if ( size != MCTP_CONTROL_HEADER + length )
				{
					return ( -1 );
				}

				if ( ( ( command == MCTP_SET_EID ) && ( ! ( packet[12] & MCTP_ASSIGNMENT_STATUS ) ) &&
						( packet[6] != endpoint ) ) ||
					( ( command == MCTP_GET_EID ) && ( packet[6] != packet[12] ) ) )
				{
					continue;
				}

				memcpy( control->Response, packet + MCTP_CONTROL_HEADER, length );

				found = 1;
			}
		}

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
	U8 packet[MCTP_CONTROL_HEADER + 2];
	U8 size;
	U64 now;
	U32 attempt;
	S32 result;

	size = MCTP_CONTROL_HEADER + ( command == MCTP_SET_EID ? 2 : 0 );
	control->Instance = ( control->Instance + 1 ) & MCTP_INSTANCE_MASK;
	control->Tag = ( control->Tag + 1 ) & MCTP_TAG_MASK;

	Legacy_MCTPFrameHeader( packet, size );

	packet[4] = 1;
	packet[5] = destination;
	packet[6] = control->Owner;
	packet[7] = MCTP_SINGLE | MCTP_TAG_OWNER | control->Tag;
	packet[8] = 0;
	packet[9] = MCTP_REQUEST | control->Instance;
	packet[10] = command;
	packet[11] = 0; // Set EID without forcing assignment
	packet[12] = endpoint;

	for ( attempt = 0; attempt <= retries; attempt++ )
	{
		if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) ||
			( Legacy_BulkTransferIO( control->Out, packet, size, FALSE, MCTP_MT3 ) != size ) )
		{
			return ( -1 );
		}

		now = Now();

		if ( ! now )
		{
			return ( -1 );
		}

		result = WaitResponse( control, command, endpoint, length, now + MCTP_MT2 );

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

S32
Legacy_MCTPControl( struct USB2_EPResource *in, struct USB2_EPResource *out, U8 owner, U8 endpoint )
{
	struct MCTPControl control;

	U64 seed;
	U8 pool;
	U8 pool_size;

	seed = Now();

	if ( ! seed )
	{
		return ( FALSE );
	}

	control.In = in;
	control.Out = out;
	control.Owner = owner;
	control.Instance = ( seed ^ ( seed >> 10 ) ) & MCTP_INSTANCE_MASK;
	control.Tag = ( seed >> 7 ) & MCTP_TAG_MASK;

	if ( ! endpoint )
	{
		if ( ! ExpectResponse( &control, MCTP_GET_EID, 0, 0, 4 ) )
		{
			return ( FALSE );
		}

		printf( "MCTP endpoint ID %u (type 0x%02X)\n", (unsigned) control.Response[1], (unsigned) control.Response[2] );

		return ( TRUE );
	}

	if ( ( ! ExpectResponse( &control, MCTP_PREPARE, MCTP_BROADCAST, 0, 1 ) ) ||
		( ! ExpectResponse( &control, MCTP_DISCOVER, MCTP_BROADCAST, 0, 1 ) ) ||
		( ! ExpectResponse( &control, MCTP_SET_EID, 0, endpoint, 4 ) ) )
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

	// A discovered endpoint stops responding to Endpoint Discovery.
	if ( Request( &control, MCTP_DISCOVER, MCTP_BROADCAST, 0, 1, 0 ) != 0 )
	{
		fputs( "MCTP endpoint discovery did not complete after assignment.\n", stderr );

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
