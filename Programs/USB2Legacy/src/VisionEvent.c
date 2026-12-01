
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

#include <proto/dos.h>
#include <time.h>

// --

#define VISION_EVENT_MAX 4096
#define VISION_EVENT_PACKET_MAX 1024
#define VISION_EVENT_HEADER 12
#define VISION_EVENT_RECORD_HEADER 12
#define VISION_EVENT_MIN ( VISION_EVENT_HEADER + VISION_EVENT_RECORD_HEADER )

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
ReadPacket( struct USB2_EPResource *in, U8 *packet, U32 timeout )
{
	struct USB2_IORequest *io;

	U32 signals;
	S32 interrupted;
	S32 error;

	error = 0;
	io = in->IORequests[0];

	interrupted = CheckSignal( SIGBREAKF_CTRL_C );

	if ( ! interrupted )
	{
		io->io_Command = CMD_READ;
		io->io_Length = in->EndPointMax;
		io->io_Data = packet;
		io->io_AllowShortPackets = TRUE;
		io->io_TimeOut = timeout;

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

		interrupted |= CheckSignal( SIGBREAKF_CTRL_C );
	}

	if ( interrupted )
	{
		fputs( "Event capture interrupted.\n", stderr );
	}
	else if ( error == USB2Err_Host_Timeout )
	{
		fputs( "Timed out waiting for a USB3 Vision event.\n", stderr );
	}
	else if ( error == USB2Err_Device_Detached )
	{
		fputs( "USB3 Vision device detached.\n", stderr );
	}
	else if ( error )
	{
		if ( error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( in );
		}

		fprintf( stderr, "USB3 Vision event read failed (USB error %ld).\n", (long) error );
	}
	else if ( io->io_Actual <= in->EndPointMax )
	{
		return ( (S32) io->io_Actual );
	}
	else
	{
		fputs( "USB3 Vision event read exceeded the packet buffer.\n", stderr );
	}

	return ( -1 );
}

// --

static S32
ValidEvents( const U8 *data, U32 size )
{
	U32 length;

	// A zero first Event Size identifies a legacy event spanning the payload.
	if ( ! Legacy_VisionLE( data, 2 ) )
	{
		return ( TRUE );
	}

	while ( size >= VISION_EVENT_RECORD_HEADER )
	{
		length = Legacy_VisionLE( data, 2 );

		if ( ( length < VISION_EVENT_RECORD_HEADER ) || ( length > size ) )
		{
			return ( FALSE );
		}

		data += length;
		size -= length;
	}

	return ( ! size );
}

// --

static S32
ReadEvent( struct USB2_EPResource *in, U8 *packet )
{
	U64 now;
	U64 deadline;
	U32 size;
	U32 length;
	S32 actual;
	S32 skipped_zlp;

	now = Now();

	deadline = now + LEGACY_TIMEOUT;
	size = 0;
	length = 0;
	skipped_zlp = FALSE;

	while ( ( now ) && ( now < deadline ) )
	{
		// Stop at the declared length even when the last USB packet is full.
		actual = ReadPacket( in, packet + size, deadline - now );

		if ( actual < 0 )
		{
			return ( -1 );
		}

		now = Now();

		if ( ( ! now ) || ( now >= deadline ) )
		{
			break;
		}

		if ( ( ! size ) && ( ! actual ) && ( ! skipped_zlp ) )
		{
			// A full-packet event can leave a terminating ZLP before the next event.
			skipped_zlp = TRUE;

			continue;
		}

		size += actual;

		if ( ( ! length ) && ( size >= VISION_EVENT_HEADER ) )
		{
			length = VISION_EVENT_HEADER + Legacy_VisionLE( packet + 8, 2 );

			if ( ( length < VISION_EVENT_MIN ) || ( length > VISION_EVENT_MAX ) ||
				( memcmp( packet, "U3VE", 4 ) ) || ( Legacy_VisionLE( packet + 4, 2 ) ) ||
				( Legacy_VisionLE( packet + 6, 2 ) != 0x0c00 ) )
			{
				break;
			}
		}

		if ( ( length ) && ( size >= length ) )
		{
			if ( ( size == length ) && ( ValidEvents( packet + VISION_EVENT_HEADER, length - VISION_EVENT_HEADER ) ) )
			{
				return ( size );
			}

			break;
		}

		if ( (U32) actual != in->EndPointMax )
		{
			break;
		}
	}

	if ( ! now )
	{
		fputs( "Could not read the USB3 Vision event timer.\n", stderr );
	}
	else if ( now >= deadline )
	{
		fputs( "Timed out waiting for a USB3 Vision event.\n", stderr );
	}
	else
	{
		fputs( "Malformed or unsupported USB3 Vision event.\n", stderr );
	}

	return ( -1 );
}

// --

static void
ShowEvents( const U8 *packet, U32 size )
{
	const U8 *data;
	U32 request;
	U32 length;

	data = packet + VISION_EVENT_HEADER;
	size -= VISION_EVENT_HEADER;

	request = Legacy_VisionLE( packet + 10, 2 );

	// ReadEvent has checked all records before we display any of them.
	while ( size )
	{
		length = Legacy_VisionLE( data, 2 );

		if ( ! length )
		{
			length = size;
		}

		printf( "Event 0x%04X, request %u, timestamp 0x%04X%04X%04X%04X ns, %u data bytes\n",
			(unsigned) Legacy_VisionLE( data + 2, 2 ), (unsigned) request,
			(unsigned) Legacy_VisionLE( data + 10, 2 ), (unsigned) Legacy_VisionLE( data + 8, 2 ),
			(unsigned) Legacy_VisionLE( data + 6, 2 ), (unsigned) Legacy_VisionLE( data + 4, 2 ),
			(unsigned) ( length - VISION_EVENT_RECORD_HEADER ) );

		data += length;
		size -= length;
	}
}

// --

static S32
Capture( struct USB2_EPResource *in, U32 count, const char *path, S32 counted )
{
	FILE *file;
	U8 *packet;
	U32 captured;
	S32 actual;
	S32 result;

	if ( ( ! in->EndPointMax ) || ( in->EndPointMax > VISION_EVENT_PACKET_MAX ) )
	{
		return ( FALSE );
	}

	packet = malloc( VISION_EVENT_MAX + in->EndPointMax );

	if ( ! packet )
	{
		return ( FALSE );
	}

	file = NULL;
	captured = 0;

	while ( captured < count )
	{
		actual = ReadEvent( in, packet );

		if ( actual < 0 )
		{
			break;
		}

		if ( ( path ) && ( ! file ) )
		{
			file = fopen( path, "wb" );

			if ( ! file )
			{
				fputs( "Could not open the event output file.\n", stderr );

				break;
			}
		}

		if ( ( file ) && ( fwrite( packet, 1, actual, file ) != (U32) actual ) )
		{
			fputs( "Could not write the event output file.\n", stderr );

			break;
		}

		ShowEvents( packet, actual );

		captured++;
	}

	result = captured == count;

	if ( ( file ) && ( fclose( file ) ) )
	{
		fputs( "Could not close the event output file.\n", stderr );

		result = FALSE;
	}

	free( packet );

	if ( counted )
	{
		printf( "Captured %u of %u event messages.\n", (unsigned) captured, (unsigned) count );
	}

	return ( result );
}

// --

S32
Legacy_VisionEvent( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *in;

	const char *path;
	U32 count;
	S32 counted;
	S32 result;

	count = 1;
	path = NULL;

	counted = ( argc ) && ( ! strcmp( argv[0], "--count" ) );

	if ( counted )
	{
		if ( ( argc < 2 ) || ( argc > 3 ) || ( ! Legacy_Number( argv[1], LEGACY_LIMIT, &count ) ) || ( ! count ) )
		{
			fputs( "Event count must be an integer from 1 to 65535.\n", stderr );

			return ( FALSE );
		}

		path = argc == 3 ? argv[2] : NULL;
	}
	else if ( argc == 1 )
	{
		path = argv[0];
	}
	else if ( argc )
	{
		return ( FALSE );
	}

	in = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	result = Capture( in, count, path, counted );

	USB2_EPRes_Release( in );

	return ( result );
}

// --
