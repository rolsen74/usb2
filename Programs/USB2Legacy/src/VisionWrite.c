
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

#define VISION_ADDRESS_SIZE 8U
#define VISION_WRITE_COUNT_SIZE 4U

struct VisionOperation
{
	U64 Address;
	U32 Length;
};

// --

static U32
Load( const char *path, U8 *data, U32 max )
{
	FILE *file;

	U32 size;
	S32 complete;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( 0 );
	}

	size = fread( data, 1, max, file );

	complete = ( fgetc( file ) == EOF ) && ( ! ferror( file ) );

	fclose( file );

	return ( complete ? size : 0 );
}

// --

static S32
CheckWrite( const U8 *reply, S32 actual, U16 status, const struct VisionOperation *operations, U32 count, S32 length_field )
{
	U32 idx;
	U32 written;
	S32 success;

	success = Legacy_VisionStatus( "write", status );

	if ( actual != (S32) ( length_field ? count * VISION_WRITE_COUNT_SIZE : 0 ) )
	{
		fputs( "GenCP write did not receive a valid acknowledgement. Camera state may have changed.\n", stderr );

		return ( FALSE );
	}

	if ( length_field )
	{
		for ( idx = 0; idx < count; idx++ )
		{
			written = Legacy_VisionLE( reply + idx * VISION_WRITE_COUNT_SIZE + 2, 2 );

			if ( ( reply[idx * VISION_WRITE_COUNT_SIZE] ) || ( reply[idx * VISION_WRITE_COUNT_SIZE + 1] ) )
			{
				fputs( "GenCP write returned invalid acknowledgement data. Camera state may have changed.\n", stderr );

				return ( FALSE );
			}

			if ( written != operations[idx].Length )
			{
				fprintf( stderr, "GenCP write %u of %u reported %u of %u bytes.\n",
					(unsigned) idx + 1, (unsigned) count, (unsigned) written, (unsigned) operations[idx].Length );

				return ( FALSE );
			}
		}
	}

	if ( ! success )
	{
		fputs( "Check the camera state before repeating the write.\n", stderr );
	}

	return ( success );
}

// --

S32
Legacy_VisionWrite( struct VisionControl *control, U32 count, char **args, S32 stacked )
{
	struct VisionOperation *operations;

	U8 *request;
	U8 *reply;
	U32 idx;
	U32 offset;
	U32 descriptor;
	U32 reply_size;
	U16 status;
	S32 actual;
	S32 result;
	S32 length_field;

	descriptor = stacked ? VISION_VECTOR_SIZE : VISION_ADDRESS_SIZE;
	length_field = ( stacked ) || ( control->Capabilities & VISION_CAP_WRITTEN_LENGTH );
	reply_size = length_field ? count * VISION_WRITE_COUNT_SIZE : 0;

	if ( ( count > ( control->CommandMax - VISION_HEADER_SIZE ) / ( descriptor + 1 ) ) ||
		( reply_size > control->AckMax - VISION_HEADER_SIZE ) )
	{
		return ( FALSE );
	}

	request = malloc( control->CommandMax );

	reply = malloc( reply_size ? reply_size : 1 );

	operations = malloc( count * sizeof( *operations ) );

	result = FALSE;

	if ( ( ! request ) || ( ! reply ) || ( ! operations ) )
	{
		goto bailout;
	}

	offset = VISION_HEADER_SIZE;

	for ( idx = 0; idx < count; idx++ )
	{
		if ( ( ! Legacy_VisionAddress( args[idx * 2], &operations[idx].Address ) ) ||
			( control->CommandMax - offset <= descriptor ) )
		{
			goto bailout;
		}

		operations[idx].Length = Load( args[idx * 2 + 1], request + offset + descriptor, control->CommandMax - offset - descriptor );

		if ( ( ! operations[idx].Length ) || ( operations[idx].Address > (U64) -1 - ( operations[idx].Length - 1 ) ) )
		{
			goto bailout;
		}

		Legacy_VisionPutLE( request + offset, 8, operations[idx].Address );

		if ( stacked )
		{
			Legacy_VisionPutLE( request + offset + 8, 2, 0 );

			Legacy_VisionPutLE( request + offset + 10, 2, operations[idx].Length );
		}

		offset += descriptor + operations[idx].Length;
	}

	actual = Legacy_VisionExchange( control, stacked ? VISION_WRITE_STACKED : VISION_WRITE_COMMAND, request, offset, reply, reply_size, &status );

	result = CheckWrite( reply, actual, status, operations, count, length_field );

bailout:
	free( operations );

	free( reply );

	free( request );

	return ( result );
}

// --
