
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "Vision.h"

#include <proto/dos.h>
#include <time.h>

// --

#define VISION_PENDING_ACK 0x0805
#define VISION_ACK_REQUIRED 0x4000
#define VISION_STATUS_ERROR 0x8000
#define VISION_STATUS_RESERVED 0x1000
#define VISION_BOOTSTRAP_MAX 1024U
#define VISION_MARGIN_US 50000U // USB packet transfer and host scheduling
#define VISION_BOOTSTRAP_US ( 300000U + VISION_MARGIN_US )
#define VISION_EXCHANGE_MAX_US 120000000U
#define VISION_ABRM_CAPABILITIES 0x01c4
#define VISION_ABRM_RESPONSE_TIME 0x01cc
#define VISION_ABRM_SBRM 0x01d8
#define VISION_SBRM_COMMAND_MAX 0x14
#define VISION_SBRM_ACK_MAX 0x18

// --

U64
Legacy_VisionLE( const U8 *bytes, U32 count )
{
	U64 value;
	U32 idx;

	value = 0;

	for ( idx = 0; idx < count; idx++ )
	{
		value |= (U64) bytes[idx] << ( idx * 8 );
	}

	return ( value );
}

// --

void
Legacy_VisionPutLE( U8 *bytes, U32 count, U64 value )
{
	U32 idx;

	for ( idx = 0; idx < count; idx++ )
	{
		bytes[idx] = value;
		value >>= 8;
	}
}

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

S32
Legacy_VisionStatus( const char *operation, U16 status )
{
	if ( status )
	{
		fprintf( stderr, "GenCP %s %s 0x%04X\n", operation,
			status & VISION_STATUS_ERROR ? "error" : "warning", (unsigned) status );
	}

	return ( ! ( status & VISION_STATUS_ERROR ) );
}

// --

static S32
ReadUSB( struct USB2_EPResource *in, U8 *data, U32 size, U64 deadline )
{
	struct USB2_IORequest *io;

	U64 now;
	U32 signals;
	S32 interrupted;
	S32 error;

	now = Now();

	if ( ( ! now ) || ( now >= deadline ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
	{
		return ( -1 );
	}

	io = in->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Length = size;
	io->io_Data = data;
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = deadline - now;
	interrupted = FALSE;

	SendIO( (PTR) io );

	while ( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( in->MsgPortBit | SIGBREAKF_CTRL_C );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			interrupted = TRUE;

			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	io->io_Data = NULL;

	return ( ( interrupted || error || io->io_Actual > size ) ? -1 : (S32) io->io_Actual );
}

// --

static S32
ReceiveAck( struct VisionControl *control, U16 id, U16 command, U8 *wire, U8 *reply, U32 limit, U16 *status )
{
	U64 now;
	U64 deadline;
	U64 maximum;
	U32 payload;
	U32 remaining;
	U32 delay;
	U16 code;
	U16 device_status;
	S32 actual;

	now = Now();

	if ( ! now )
	{
		return ( -1 );
	}

	deadline = now + control->Timeout;
	maximum = now + VISION_EXCHANGE_MAX_US;

	while ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		// Read one USB packet to find the frame size, even for an old reply.
		actual = ReadUSB( control->In, wire, control->In->EndPointMax, deadline );

		if ( ! actual )
		{
			continue;
		}

		if ( ( actual < (S32) VISION_HEADER_SIZE ) || ( memcmp( wire, "U3VC", 4 ) ) )
		{
			break;
		}

		payload = Legacy_VisionLE( wire + 8, 2 );

		if ( payload < (U32) actual - VISION_HEADER_SIZE )
		{
			break;
		}

		remaining = payload - ( (U32) actual - VISION_HEADER_SIZE );

		// A continuation is only valid if the first packet did not end the transfer.
		if ( remaining )
		{
			if ( ( (U32) actual != control->In->EndPointMax ) ||
				( ReadUSB( control->In, wire + actual, remaining, deadline ) != (S32) remaining ) )
			{
				break;
			}
		}

		now = Now();

		if ( ( ! now ) || ( now >= deadline ) )
		{
			break;
		}

		if ( Legacy_VisionLE( wire + 10, 2 ) != id )
		{
			continue;
		}

		code = Legacy_VisionLE( wire + 6, 2 );

		device_status = Legacy_VisionLE( wire + 4, 2 );

		if ( code == VISION_PENDING_ACK )
		{
			if ( ( device_status ) || ( payload != 4 ) || ( wire[12] ) || ( wire[13] ) )
			{
				break;
			}

			delay = Legacy_VisionLE( wire + 14, 2 );

			deadline = now + delay * 1000 + VISION_MARGIN_US;

			if ( deadline > maximum )
			{
				deadline = maximum;
			}

			continue;
		}

		if ( ( code != command + 1 ) || ( payload > limit ) || ( device_status & VISION_STATUS_RESERVED ) )
		{
			break;
		}

		*status = device_status;

		if ( payload )
		{
			memcpy( reply, wire + VISION_HEADER_SIZE, payload );
		}

		return ( payload );
	}

	return ( -1 );
}

// --

S32
Legacy_VisionExchange( struct VisionControl *control, U16 command, U8 *request, U32 size, U8 *reply, U32 limit, U16 *status )
{
	U8 *wire;
	U16 id;
	S32 actual;

	*status = 0;

	if ( ( size < VISION_HEADER_SIZE ) || ( size > control->CommandMax ) ||
		( limit > control->AckMax - VISION_HEADER_SIZE ) || ( control->In->EndPointMax < VISION_HEADER_SIZE ) ||
		( control->In->EndPointMax > VISION_PACKET_MAX ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
	{
		return ( -1 );
	}

	wire = malloc( VISION_PACKET_MAX );

	if ( ! wire )
	{
		return ( -1 );
	}

	id = control->RequestID++;

	if ( ! control->RequestID )
	{
		control->RequestID = 1;
	}

	memcpy( request, "U3VC", 4 );

	Legacy_VisionPutLE( request + 4, 2, VISION_ACK_REQUIRED );

	Legacy_VisionPutLE( request + 6, 2, command );

	Legacy_VisionPutLE( request + 8, 2, size - VISION_HEADER_SIZE );

	Legacy_VisionPutLE( request + 10, 2, id );

	actual = Legacy_BulkTransferIO( control->Out, request, size, FALSE, control->Timeout );

	if ( actual == (S32) size )
	{
		actual = ReceiveAck( control, id, command, wire, reply, limit, status );
	}
	else
	{
		actual = -1;
	}

	if ( actual < 0 )
	{
		if ( control->In->IORequests[0]->io_Error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( control->In );
		}

		if ( control->Out->IORequests[0]->io_Error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( control->Out );
		}
	}

	free( wire );

	return ( actual );
}

// --

S32
Legacy_VisionBootstrap( struct VisionControl *control )
{
	U8 data[8];

	if ( ! Legacy_VisionRead( control, VISION_ABRM_SBRM, sizeof( data ), data ) )
	{
		return ( FALSE );
	}

	control->Bootstrap = Legacy_VisionLE( data, sizeof( data ) );

	return ( control->Bootstrap != 0 );
}

// --

void
Legacy_VisionInit( struct VisionControl *control, struct USB2_EPResource *in, struct USB2_EPResource *out )
{
	memset( control, 0, sizeof( *control ) );

	control->In = in;
	control->Out = out;
	control->CommandMax = VISION_BOOTSTRAP_MAX;
	control->AckMax = VISION_BOOTSTRAP_MAX;
	control->Timeout = LEGACY_TIMEOUT;
}

// --

S32
Legacy_VisionOpen( struct VisionControl *control, struct USB2_EPResource *in, struct USB2_EPResource *out, S32 configure )
{
	U8 data[8];
	U32 response;
	U32 command_max;
	U32 ack_max;

	Legacy_VisionInit( control, in, out );

	control->Timeout = VISION_BOOTSTRAP_US;

	// Request ID zero reads the version without reusing a cached response.
	if ( ! Legacy_VisionRead( control, 0, 4, data ) )
	{
		return ( FALSE );
	}

	control->Version = Legacy_VisionLE( data, 4 );

	if ( ! configure )
	{
		return ( TRUE );
	}

	if ( ! Legacy_VisionRead( control, VISION_ABRM_RESPONSE_TIME, 4, data ) )
	{
		return ( FALSE );
	}

	response = Legacy_VisionLE( data, 4 );

	if ( response > 300 )
	{
		return ( FALSE );
	}

	control->Timeout = response * 1000 + VISION_MARGIN_US;

	if ( ! Legacy_VisionRead( control, VISION_ABRM_CAPABILITIES, 8, data ) )
	{
		return ( FALSE );
	}

	control->Capabilities = Legacy_VisionLE( data, 8 );

	if ( ( ! Legacy_VisionBootstrap( control ) ) || ( control->Bootstrap > (U64) -1 - ( VISION_SBRM_ACK_MAX + 3 ) ) ||
		( ! Legacy_VisionRead( control, control->Bootstrap + VISION_SBRM_COMMAND_MAX, 4, data ) ) )
	{
		return ( FALSE );
	}

	command_max = Legacy_VisionLE( data, 4 );

	if ( ! Legacy_VisionRead( control, control->Bootstrap + VISION_SBRM_ACK_MAX, 4, data ) )
	{
		return ( FALSE );
	}

	ack_max = Legacy_VisionLE( data, 4 );

	if ( ( command_max < VISION_HEADER_SIZE + 12 ) || ( ack_max < VISION_HEADER_SIZE + 4 ) )
	{
		return ( FALSE );
	}

	control->CommandMax = command_max < VISION_PACKET_MAX ? command_max : VISION_PACKET_MAX;
	control->AckMax = ack_max < VISION_PACKET_MAX ? ack_max : VISION_PACKET_MAX;

	return ( TRUE );
}

// --
