
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "BulkDisplay.h"
#include <proto/dos.h>

// --

#define BDP_SET_TIME_SYNC 0x02
#define BDP_SEND_COMMAND 0x03
#define BDP_GET_RESPONSE 0x81
#define BDP_TIME_REPORT_SIZE 10U
#define BDP_HEADER_LIMIT 1000000U
#define BDP_PAYLOAD_LIMIT ( 16U * 1024U * 1024U )
#define BDP_BULK_CHUNK 65536U
#define BDP_QUEUE_IDLE 50000U
#define BDP_CONTROL_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )
#define BDP_CONTROL_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )

// --

static U8 *
Load( const char *path, U32 limit, U32 *size )
{
	FILE *file;

	U8 *data;
	U8 *grown;
	U32 capacity;
	U32 wanted;
	S32 failed;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		fprintf( stderr, "Could not open %s.\n", path );

		return ( NULL );
	}

	data = NULL;
	capacity = 0;
	*size = 0;
	failed = FALSE;

	while ( *size <= limit )
	{
		wanted = capacity ? capacity * 2 : 4096;

		if ( wanted > limit + 1 )
		{
			wanted = limit + 1;
		}

		grown = realloc( data, wanted );

		if ( ! grown )
		{
			failed = TRUE;
			break;
		}

		data = grown;

		*size += fread( data + capacity, 1, wanted - capacity, file );

		capacity = wanted;

		if ( *size < capacity )
		{
			break;
		}
	}

	if ( ( failed ) || ( ferror( file ) ) || ( ! *size ) || ( *size > limit ) )
	{
		free( data );

		data = NULL;
	}

	if ( fclose( file ) )
	{
		free( data );

		data = NULL;
	}

	if ( ! data )
	{
		fprintf( stderr, "Could not read %s as a file of 1 to %u bytes.\n", path, (unsigned) limit );
	}

	return ( data );
}

// --

static S32
ControlFailed( struct USB2_Register *reg )
{
	struct USB2_EPResource *resource;

	resource = reg->Res_Control;

	if ( ( resource ) && ( resource->IORequests ) && ( resource->IORequests[0] ) &&
		( resource->IORequests[0]->io_Error == USB2Err_Device_Detached ) )
	{
		return ( BDP_DETACHED );
	}

	return ( FALSE );
}

// --

static S32
TimeSync( struct USB2_Register *reg, U16 number, const char *path )
{
	U8 *data;
	U32 size;
	S32 result;

	data = Load( path, BDP_TIME_REPORT_SIZE, &size );

	if ( ! data )
	{
		return ( FALSE );
	}

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		free( data );

		return ( BDP_CANCELLED );
	}

	result = FALSE;

	if ( size == BDP_TIME_REPORT_SIZE )
	{
		result = Legacy_Control( reg, BDP_CONTROL_OUT, BDP_SET_TIME_SYNC, 0, number, data, size ) == (S32) size;

		if ( ! result )
		{
			result = ControlFailed( reg );
		}
	}

	free( data );

	if ( result <= 0 )
	{
		fputs( "Bulk Display SET_TIME_SYNC requires a ten-byte time correlation report and a successful USB transfer.\n", stderr );
	}

	return ( result );
}

// --

static S32
GetResponse( struct USB2_Register *reg, U16 index, U32 pending, U64 deadline )
{
	U8 *reply;
	U64 now;
	U32 idx;
	S32 actual;

	now = BDP_Now();

	if ( ( ! now ) || ( now >= deadline ) )
	{
		return ( FALSE );
	}

	reply = malloc( pending );

	if ( ! reply )
	{
		return ( FALSE );
	}

	actual = Legacy_ControlTimeout( reg, BDP_CONTROL_IN, BDP_GET_RESPONSE, 0, index, reply, pending, deadline - now );

	if ( actual == (S32) pending )
	{
		printf( "Response for sink %u", (unsigned) index >> 8 );

		for ( idx = 0; idx < pending; idx++ )
		{
			printf( " %02X", (unsigned) reply[idx] );
		}

		putchar( '\n' );
	}
	else
	{
		fputs( "Bulk Display GET_BDP_RSP did not return the announced response.\n", stderr );
	}

	free( reply );

	return ( actual == (S32) pending ? TRUE : ControlFailed( reg ) );
}

// --

S32
BDP_GetResponse( struct USB2_Register *reg, U16 index, U32 pending )
{
	return ( GetResponse( reg, index, pending, BDP_Now() + LEGACY_TIMEOUT ) );
}

// --

S32
BDP_DispatchNotice( struct USB2_Register *reg, U16 number, const struct BDPMap *map, const struct BDPNotice *notice, U64 deadline )
{
	BDP_ShowNotice( notice );

	if ( ! notice->PendingLength )
	{
		return ( TRUE );
	}

	if ( notice->PendingLength > map->ControlLimit )
	{
		fputs( "Bulk Display response exceeds the host controller's control-transfer limit.\n", stderr );

		return ( FALSE );
	}

	return ( GetResponse( reg, ( notice->Sink << 8 ) | number, notice->PendingLength, deadline ) );
}

// --

static S32
ReceiveResponse( struct USB2_Register *reg, struct USB2_EPResource *endpoint, const struct BDPMap *map,
	U16 number, U32 sink, S32 drain )
{
	struct BDPNotice notice;

	U64 deadline;
	S32 status;

	deadline = BDP_Now() + LEGACY_TIMEOUT;

	while ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		status = BDP_ReadNotice( endpoint, map, &notice, deadline, drain ? BDP_QUEUE_IDLE : 0 );

		if ( status == BDP_IDLE )
		{
			if ( ( drain ) && ( BDP_Now() < deadline ) && ( ! CheckSignal( SIGBREAKF_CTRL_C ) ) )
			{
				return ( TRUE );
			}

			break;
		}

		if ( status <= 0 )
		{
			return ( status );
		}

		status = BDP_DispatchNotice( reg, number, map, &notice, deadline );

		if ( status <= 0 )
		{
			return ( status );
		}

		if ( ( ! drain ) && ( notice.Type == BDP_RESPONSE_READY ) && ( notice.Sink == sink ) )
		{
			return ( TRUE );
		}
	}

	fputs( drain ? "Bulk Display response queue did not become idle.\n" :
		"No matching Bulk Display response arrived before the deadline.\n", stderr );

	return ( FALSE );
}

// --

static S32
Command( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map, struct USB2_EPResource *notification, U32 sink, const char *path )
{
	struct USB2_EPResource *endpoint;

	U8 *data;
	U32 size;
	U16 index;
	S32 result;

	data = Load( path, map->ControlLimit, &size );

	if ( ! data )
	{
		return ( FALSE );
	}

	result = FALSE;
	index = ( sink << 8 ) | target->Interface.IFC_Num;

	endpoint = notification ? notification : Legacy_InterruptInput( reg, target );

	if ( ( endpoint ) && ( endpoint->EndPointMax == BDP_PACKET_SIZE ) )
	{
		result = ReceiveResponse( reg, endpoint, map, target->Interface.IFC_Num, sink, TRUE );

		if ( ( result > 0 ) && ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
		{
			result = BDP_CANCELLED;
		}

		if ( result > 0 )
		{
			if ( Legacy_Control( reg, BDP_CONTROL_OUT, BDP_SEND_COMMAND, 0, index, data, size ) == (S32) size )
			{
				result = ReceiveResponse( reg, endpoint, map, target->Interface.IFC_Num, sink, FALSE );

				if ( ( result <= 0 ) && ( result != BDP_DETACHED ) )
				{
					fputs( "Command completion is uncertain. Reinitialize the sink before resending.\n", stderr );
				}
			}
			else
			{
				fputs( "Bulk Display SEND_BDP_CMD failed.\n", stderr );

				result = ControlFailed( reg );

				if ( ! result )
				{
					fputs( "Command completion is uncertain. Reinitialize the sink before resending.\n", stderr );
				}
			}
		}
	}
	else
	{
		fputs( "Could not open the Bulk Display notification endpoint.\n", stderr );
	}

	if ( ( endpoint ) && ( ! notification ) )
	{
		USB2_EPRes_Release( endpoint );
	}

	free( data );

	return ( result );
}

// --

static S32
WritePart( struct USB2_EPResource *endpoint, U8 *data, U32 size, const char *phase )
{
	struct USB2_IORequest *io;

	U32 offset;
	U32 chunk;
	U32 capacity;
	S32 actual;

	io = endpoint->IORequests[0];
	capacity = BDP_BULK_CHUNK - BDP_BULK_CHUNK % endpoint->EndPointMax;
	offset = 0;

	while ( offset < size )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			fprintf( stderr, "Bulk Display %s cancelled after %lu confirmed bytes of %lu.\n",
				phase, (unsigned long) offset, (unsigned long) size );

			return ( BDP_CANCELLED );
		}

		chunk = size - offset;

		if ( chunk > capacity )
		{
			chunk = capacity;
		}

		// Packet-aligned intermediate writes leave the logical USB transfer open.
		io->io_AddZeroPackets = offset + chunk == size;

		actual = Legacy_BulkTransfer( endpoint, data + offset, chunk, FALSE );

		if ( actual != (S32) chunk )
		{
			fprintf( stderr, "Bulk Display %s failed after %lu confirmed bytes of %lu (USB error %ld).\n",
				phase, (unsigned long) offset,
				(unsigned long) size, (long) io->io_Error );

			return ( io->io_Error == USB2Err_Device_Detached ? BDP_DETACHED : FALSE );
		}

		offset += chunk;
	}

	return ( TRUE );
}

// --

static S32
SendData( struct USB2_Register *reg, U32 number, U8 address, const char *header_path, const char *payload_path )
{
	struct USB2_EPResource *endpoint;

	U8 *header;
	U8 *payload;
	U32 header_size;
	U32 payload_size;
	S32 result;

	header = Load( header_path, BDP_HEADER_LIMIT, &header_size );

	if ( ! header )
	{
		return ( FALSE );
	}

	payload = Load( payload_path, BDP_PAYLOAD_LIMIT, &payload_size );

	if ( ! payload )
	{
		free( header );

		return ( FALSE );
	}

	result = FALSE;

	endpoint = Legacy_BulkEndpoint( reg, number, address );

	if ( endpoint )
	{
		if ( ( endpoint->EndPointMax == 512 ) || ( endpoint->EndPointMax == 1024 ) )
		{
			result = WritePart( endpoint, header, header_size, "header" );

			if ( result > 0 )
			{
				result = WritePart( endpoint, payload, payload_size, "payload" );
			}
		}

		USB2_EPRes_Release( endpoint );
	}

	free( payload );

	free( header );

	if ( result <= 0 )
	{
		fputs( "Bulk Display data transfer failed. Reinitialize the stream before resending.\n", stderr );
	}

	return ( result );
}

// --

S32
BDP_Transfer( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map,
	struct USB2_EPResource *notification, U32 sink, int argc, char **argv )
{
	if ( ( argc == 3 ) && ( ! strcmp( argv[0], "time-sync" ) ) )
	{
		return ( TimeSync( reg, target->Interface.IFC_Num, argv[2] ) );
	}

	if ( ( argc == 4 ) && ( ! strcmp( argv[0], "secondary" ) ) )
	{
		return ( SendData( reg, target->Interface.IFC_Num, map->Secondary, argv[2], argv[3] ) );
	}

	if ( ( argc == 4 ) && ( ! strcmp( argv[0], "command" ) ) )
	{
		return ( Command( reg, target, map, notification, sink, argv[3] ) );
	}

	if ( ( argc == 5 ) && ( ! strcmp( argv[0], "primary" ) ) )
	{
		return ( SendData( reg, target->Interface.IFC_Num, map->Primary[sink], argv[3], argv[4] ) );
	}

	return ( FALSE );
}

// --
