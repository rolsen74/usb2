
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

#include <errno.h>

// --

#define VISION_HEADER_SIZE 12
#define VISION_MAX_ACK 512
#define VISION_MAX_READ ( VISION_MAX_ACK - VISION_HEADER_SIZE )
#define VISION_READ_COMMAND 0x0800
#define VISION_READ_ACK 0x0801
#define VISION_PENDING_ACK 0x0805
#define VISION_ACK_REQUIRED 0x4000

// --

static U64
ReadLE( const U8 *bytes, U32 count )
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

static void
WriteLE( U8 *bytes, U32 count, U64 value )
{
	U32 idx;

	for ( idx = 0; idx < count; idx++ )
	{
		bytes[idx] = value;
		value >>= 8;
	}
}

// --

static S32
ReadRegister( struct USB2_EPResource *in, struct USB2_EPResource *out, U16 id, U64 address, U16 length, U8 *data )
{
	U8 request[24];
	U8 reply[VISION_MAX_ACK];
	U32 payload;
	U32 capacity;
	U32 tries;
	U16 code;
	U16 status;
	S32 actual;

	memset( request, 0, sizeof( request ) );

	memcpy( request, "U3VC", 4 );

	WriteLE( request + 4, 2, VISION_ACK_REQUIRED );

	WriteLE( request + 6, 2, VISION_READ_COMMAND );

	WriteLE( request + 8, 2, sizeof( request ) - VISION_HEADER_SIZE );

	WriteLE( request + 10, 2, id );

	WriteLE( request + 12, 8, address );

	WriteLE( request + 22, 2, length );

	if ( Legacy_BulkTransfer( out, request, sizeof( request ), FALSE ) != sizeof( request ) )
	{
		return ( FALSE );
	}

	capacity = VISION_HEADER_SIZE + ( length < 4 ? 4 : length );

	for ( tries = 0; tries < 4; tries++ )
	{
		actual = Legacy_BulkTransfer( in, reply, capacity, TRUE );

		if ( ( actual < VISION_HEADER_SIZE ) || ( memcmp( reply, "U3VC", 4 ) ) )
		{
			return ( FALSE );
		}

		payload = ReadLE( reply + 8, 2 );

		if ( payload != (U32) actual - VISION_HEADER_SIZE )
		{
			return ( FALSE );
		}

		if ( ReadLE( reply + 10, 2 ) != id )
		{
			continue;
		}

		status = ReadLE( reply + 4, 2 );

		code = ReadLE( reply + 6, 2 );

		if ( status )
		{
			fprintf( stderr, "GenCP status 0x%04X\n", (unsigned) status );

			return ( FALSE );
		}

		if ( ( code == VISION_PENDING_ACK ) && ( payload == 4 ) )
		{
			continue;
		}

		if ( ( code != VISION_READ_ACK ) || ( payload != length ) )
		{
			return ( FALSE );
		}

		memcpy( data, reply + VISION_HEADER_SIZE, length );

		return ( TRUE );
	}

	return ( FALSE );
}

// --

static S32
Read( struct USB2_EPResource *in, struct USB2_EPResource *out, U64 address, U32 length, const char *path )
{
	FILE *file;

	U8 data[VISION_MAX_READ];
	U64 bootstrap;
	U32 limit;
	U32 written;

	if ( ! path )
	{
		if ( ! ReadRegister( in, out, 1, 0, 4, data ) )
		{
			return ( FALSE );
		}

		printf( "GenCP version %u.%u\n", (unsigned) ReadLE( data + 2, 2 ), (unsigned) ReadLE( data, 2 ) );

		return ( TRUE );
	}

	if ( ! ReadRegister( in, out, 1, 0x01d8, 8, data ) )
	{
		return ( FALSE );
	}

	bootstrap = ReadLE( data, 8 );

	if ( ( ! bootstrap ) || ( bootstrap > (U64) -1 - 0x18 ) ||
		( ! ReadRegister( in, out, 2, bootstrap + 0x18, 4, data ) ) )
	{
		return ( FALSE );
	}

	limit = ReadLE( data, 4 );

	if ( ( VISION_HEADER_SIZE + length > limit ) ||
		( ! ReadRegister( in, out, 3, address, length, data ) ) )
	{
		return ( FALSE );
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, length, file );

	return ( ( fclose( file ) == 0 ) && ( written == length ) );
}

// --

S32
Legacy_Vision( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	const char *path;
	char *end;
	U64 address;
	U32 length;
	U32 number;
	S32 result;

	path = NULL;
	address = 0;
	length = 0;
	number = target->Interface.IFC_Num;
	result = FALSE;

	if ( argc )
	{
		if ( ( argc != 4 ) || ( strcmp( argv[0], "read" ) ) ||
			( ! Legacy_Number( argv[2], VISION_MAX_READ, &length ) ) || ( ! length ) )
		{
			return ( FALSE );
		}

		if ( ( argv[1][0] < '0' ) || ( argv[1][0] > '9' ) )
		{
			return ( FALSE );
		}

		errno = 0;

		address = strtoull( argv[1], &end, ( argv[1][0] == '0' &&
			( argv[1][1] == 'x' || argv[1][1] == 'X' ) ) ? 16 : 10 );

		if ( ( errno ) || ( *end ) || ( address > (U64) -1 - ( length - 1 ) ) )
		{
			return ( FALSE );
		}

		path = argv[3];
	}

	out = Legacy_BulkEndpoint( reg, number, target->Outputs[0] );

	if ( ! out )
	{
		return ( FALSE );
	}

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( in )
	{
		result = Read( in, out, address, length, path );

		USB2_EPRes_Release( in );
	}

	USB2_EPRes_Release( out );

	return ( result );
}

// --
