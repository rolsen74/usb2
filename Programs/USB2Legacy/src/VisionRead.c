
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "Vision.h"

// --

S32
Legacy_VisionRead( struct VisionControl *control, U64 address, U16 length, U8 *data )
{
	U8 request[VISION_HEADER_SIZE + VISION_VECTOR_SIZE];
	U16 status;
	S32 actual;

	if ( ( ! length ) || ( address > (U64) -1 - ( length - 1 ) ) )
	{
		return ( FALSE );
	}

	Legacy_VisionPutLE( request + VISION_HEADER_SIZE, 8, address );

	Legacy_VisionPutLE( request + VISION_HEADER_SIZE + 8, 2, 0 );

	Legacy_VisionPutLE( request + VISION_HEADER_SIZE + 10, 2, length );

	actual = Legacy_VisionExchange( control, VISION_READ_COMMAND, request, sizeof( request ), data, length, &status );

	return ( ( Legacy_VisionStatus( "read", status ) ) && ( actual == length ) );
}

// --

static S32
Save( const char *path, const U8 *data, U32 size )
{
	FILE *file;

	U32 written;

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, size, file );

	return ( ( fclose( file ) == 0 ) && ( written == size ) );
}

// --

S32
Legacy_VisionReadFile( struct VisionControl *control, char **args )
{
	U8 *data;
	U64 address;
	U32 length;
	S32 result;

	if ( ( ! Legacy_VisionAddress( args[0], &address ) ) || ( ! Legacy_Number( args[1], control->AckMax - VISION_HEADER_SIZE, &length ) ) ||
		( ! length ) )
	{
		return ( FALSE );
	}

	data = malloc( length );

	if ( ! data )
	{
		return ( FALSE );
	}

	result = Legacy_VisionRead( control, address, length, data ) && Save( args[2], data, length );

	free( data );

	return ( result );
}

// --

S32
Legacy_VisionReadStack( struct VisionControl *control, U32 count, const char *path, char **args )
{
	U8 *request;
	U8 *data;
	U8 *entry;
	U64 address;
	U32 length;
	U32 size;
	U32 idx;
	U32 total;
	U16 status;
	S32 actual;
	S32 result;

	if ( count > ( control->CommandMax - VISION_HEADER_SIZE ) / VISION_VECTOR_SIZE )
	{
		return ( FALSE );
	}

	size = VISION_HEADER_SIZE + count * VISION_VECTOR_SIZE;

	request = malloc( size );

	if ( ! request )
	{
		return ( FALSE );
	}

	total = 0;
	result = FALSE;

	for ( idx = 0; idx < count; idx++ )
	{
		if ( ( ! Legacy_VisionAddress( args[idx * 2], &address ) ) ||
			( ! Legacy_Number( args[idx * 2 + 1], control->AckMax - VISION_HEADER_SIZE - total, &length ) ) ||
			( ! length ) || ( address > (U64) -1 - ( length - 1 ) ) )
		{
			goto bailout;
		}

		entry = request + VISION_HEADER_SIZE + idx * VISION_VECTOR_SIZE;
		total += length;

		Legacy_VisionPutLE( entry, 8, address );

		Legacy_VisionPutLE( entry + 8, 2, 0 );

		Legacy_VisionPutLE( entry + 10, 2, length );
	}

	data = malloc( total );

	if ( data )
	{
		actual = Legacy_VisionExchange( control, VISION_READ_STACKED, request, size, data, total, &status );

		if ( ( Legacy_VisionStatus( "stacked read", status ) ) && ( actual == (S32) total ) )
		{
			result = Save( path, data, total );
		}

		free( data );
	}

bailout:
	free( request );

	return ( result );
}

// --
