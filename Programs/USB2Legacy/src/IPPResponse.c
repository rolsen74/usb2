
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "IPP.h"

#include <ctype.h>
#include <errno.h>
#include <strings.h>
#include <time.h>

// --

#define IPP_DISCARD_MAX ( 8U * 1024 * 1024 )
#define IPP_REPLY_DEADLINE_US 60000000U

// --

static U64
ReplyTime( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 );
}

// --

static S32
Fill( struct IPPReader *reader )
{
	U64 now;
	U64 remaining;
	U32 timeout;
	U32 attempt;
	S32 length;

	if ( reader->Start < reader->End )
	{
		return ( TRUE );
	}

	for ( attempt = 0; attempt < 4; attempt++ )
	{
		now = ReplyTime();

		if ( ( ! now ) || ( now >= reader->Deadline ) )
		{
			return ( FALSE );
		}

		remaining = reader->Deadline - now;
		timeout = remaining < IPP_TIMEOUT ? remaining : IPP_TIMEOUT;

		length = Legacy_BulkTransferTimeout( reader->Endpoint, reader->Data, sizeof( reader->Data ), TRUE, timeout );

		if ( length < 0 )
		{
			return ( FALSE );
		}

		if ( length )
		{
			reader->Start = 0;
			reader->End = length;

			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static S32
Line( struct IPPReader *reader, char *line, U32 capacity )
{
	U32 length;
	U8 byte;

	for ( length = 0; length < capacity; length++ )
	{
		if ( ! Fill( reader ) )
		{
			return ( -1 );
		}

		byte = reader->Data[reader->Start++];

		if ( byte == '\n' )
		{
			if ( ( ! length ) || ( line[length - 1] != '\r' ) )
			{
				return ( -1 );
			}

			line[length - 1] = 0;

			return ( length - 1 );
		}

		if ( ( ! byte ) || ( ( length ) && ( line[length - 1] == '\r' ) ) )
		{
			return ( -1 );
		}

		line[length] = byte;
	}

	return ( -1 );
}

// --

static S32
ReadBody( struct IPPReader *reader, U8 *body, U32 size )
{
	U32 amount;

	while ( size )
	{
		if ( ! Fill( reader ) )
		{
			return ( FALSE );
		}

		amount = reader->End - reader->Start;

		if ( amount > size )
		{
			amount = size;
		}

		if ( body )
		{
			memcpy( body, reader->Data + reader->Start, amount );

			body += amount;
		}

		reader->Start += amount;
		size -= amount;
	}

	return ( TRUE );
}

// --

static S32
Number( const char *text, char **end, U32 base, U32 capacity, U32 *number )
{
	unsigned long parsed;

	if ( ( base == 16 ) ? ! isxdigit( (U8) *text ) : ! isdigit( (U8) *text ) )
	{
		return ( FALSE );
	}

	if ( ( base == 16 ) && ( text[0] == '0' ) && ( ( text[1] == 'x' ) || ( text[1] == 'X' ) ) )
	{
		return ( FALSE );
	}

	errno = 0;

	parsed = strtoul( text, end, base );

	if ( ( errno ) || ( parsed > capacity ) )
	{
		return ( FALSE );
	}

	*number = parsed;

	return ( TRUE );
}

// --

static S32
ReadChunks( struct IPPReader *reader, U8 *body, U32 capacity )
{
	char line[1024];
	char *end;
	U32 total;
	U32 amount;
	U32 idx;
	S32 length;

	total = 0;

	for ( ; ; )
	{
		length = Line( reader, line, sizeof( line ) );

		if ( ( length < 1 ) || ( ! Number( line, &end, 16, IPP_DISCARD_MAX - total, &amount ) ) ||
			( ( *end ) && ( *end != ';' ) ) )
		{
			return ( -1 );
		}

		if ( ! amount )
		{
			for ( idx = 0; idx < 64; idx++ )
			{
				length = Line( reader, line, sizeof( line ) );

				if ( length <= 0 )
				{
					return ( length == 0 ? (S32) total : -1 );
				}
			}

			return ( -1 );
		}

		if ( ( ! ReadBody( reader, total + amount <= capacity ? body + total : NULL, amount ) ) ||
			( Line( reader, line, sizeof( line ) ) != 0 ) )
		{
			return ( -1 );
		}

		total += amount;
	}
}

// --

static S32
ReadMessage( struct IPPReader *reader, U8 *body, U32 capacity )
{
	char line[1024];
	char *value;
	char *end;
	U32 status;
	U32 attempt;
	U32 size;
	U32 idx;
	S32 length;
	S32 has_size;
	S32 chunked;
	S32 is_ipp;
	S32 body_size;

	reader->Framed = FALSE;

	for ( attempt = 0; attempt < 8; attempt++ )
	{
		length = Line( reader, line, sizeof( line ) );

		if ( ( length < 12 ) || ( strncmp( line, "HTTP/1.1 ", 9 ) ) ||
			( ! Number( line + 9, &end, 10, 599, &status ) ) ||
			( end != line + 12 ) || ( ( *end ) && ( *end != ' ' ) ) )
		{
			return ( -1 );
		}

		has_size = FALSE;
		chunked = FALSE;
		is_ipp = FALSE;
		size = 0;

		for ( idx = 0; idx < 128; idx++ )
		{
			length = Line( reader, line, sizeof( line ) );

			if ( length <= 0 )
			{
				break;
			}

			value = strchr( line, ':' );

			if ( ! value )
			{
				return ( -1 );
			}

			*value++ = 0;

			while ( ( *value == ' ' ) || ( *value == '\t' ) )
			{
				value++;
			}

			end = line + length;

			while ( ( end > value ) && ( ( end[-1] == ' ' ) || ( end[-1] == '\t' ) ) )
			{
				*--end = 0;
			}

			if ( ! strcasecmp( line, "Content-Length" ) )
			{
				if ( ( has_size ) || ( ! Number( value, &end, 10, IPP_DISCARD_MAX, &size ) ) || ( *end ) )
				{
					return ( -1 );
				}

				has_size = TRUE;
			}
			else if ( ! strcasecmp( line, "Transfer-Encoding" ) )
			{
				if ( ( chunked ) || ( strcasecmp( value, "chunked" ) ) )
				{
					return ( -1 );
				}

				chunked = TRUE;
			}
			else if ( ! strcasecmp( line, "Content-Type" ) )
			{
				is_ipp = ( ! strncasecmp( value, "application/ipp", 15 ) ) &&
					( ( ! value[15] ) || ( value[15] == ';' ) );
			}
		}

		if ( length != 0 )
		{
			return ( -1 );
		}

		if ( ( status >= 100 ) && ( status < 200 ) && ( status != 101 ) )
		{
			continue;
		}

		body_size = -1;

		// Consume a framed response even if its status or media type is unexpected.
		if ( has_size != chunked )
		{
			if ( chunked )
			{
				body_size = ReadChunks( reader, body, capacity );
			}
			else if ( ReadBody( reader, size <= capacity ? body : NULL, size ) )
			{
				body_size = size;
			}
		}

		reader->Framed = ( body_size >= 0 ) && ( reader->Start == reader->End );

		if ( status != 200 )
		{
			fprintf( stderr, "Printer returned HTTP status %u.\n", (unsigned) status );

			return ( -1 );
		}

		return ( ( is_ipp ) && ( body_size >= 0 ) && ( (U32) body_size <= capacity ) ? body_size : -1 );
	}

	return ( -1 );
}

// --

S32
IPP_ReadResponse( struct IPPReader *reader, U8 *body, U32 capacity, U32 request_id )
{
	U64 now;
	U32 attempt;
	U32 id;
	S32 size;

	now = ReplyTime();

	if ( ! now )
	{
		return ( -1 );
	}

	reader->Deadline = now + IPP_REPLY_DEADLINE_US;

	for ( attempt = 0; attempt < 4; attempt++ )
	{
		size = ReadMessage( reader, body, capacity );

		if ( ( size < 9 ) || ( ( body[0] != 1 ) && ( body[0] != 2 ) ) )
		{
			return ( -1 );
		}

		id = ( (U32) body[4] << 24 ) | ( (U32) body[5] << 16 ) | ( (U32) body[6] << 8 ) | body[7];

		if ( id == request_id )
		{
			return ( size );
		}
	}

	fputs( "Printer did not return a matching IPP response.\n", stderr );

	return ( -1 );
}

// --
