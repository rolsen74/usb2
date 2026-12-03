
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Tool.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --

#define AV_CAPTURE_LIMIT ( USB2_AV_MAX_CAPTURE_PACKETS * ( 49152U + 2 ) )
#define AV_FRAME_LIMIT ( 64U * 1024U * 1024U )
#define AV_VIDEO_HEADER 32U

// --

static U32
Word( const U8 *data )
{
	return ( data[0] | ( (U32) data[1] << 8 ) );
}

// --

static S32
Record( const U8 **next, U32 *size, const U8 **packet, U32 *length )
{
	if ( *size < 2 )
	{
		return ( FALSE );
	}

	*length = Word( *next );

	*next += 2;
	*size -= 2;
	*packet = *next;

	if ( *length == USB2_ISO_PACKET_ERROR )
	{
		return ( TRUE );
	}

	if ( *length > *size )
	{
		return ( FALSE );
	}

	*next += *length;
	*size -= *length;

	return ( TRUE );
}

// --

static S32
ExtendedAudio( const U8 **packet, U32 *length, U32 *control )
{
	const U8 *data;
	U32 flags;
	U32 header;
	U32 offset;
	U32 size;

	data = *packet;

	if ( *length < 4 )
	{
		return ( FALSE );
	}

	flags = Word( data );

	header = Word( data + 2 );

	if ( ( flags & ~7U ) || ( header > *length - 4 ) ||
		( ( ( flags & 1 ) != 0 ) != ( header != 0 ) ) || ( ( flags & 4 ) && ( ! *control ) ) )
	{
		return ( FALSE );
	}

	for ( offset = 4; offset < 4 + header; offset += size )
	{
		size = data[offset];

		if ( ( size < 2 ) || ( size > 4 + header - offset ) || ( data[offset + 1] == 1 ) )
		{
			// A protected stream is outside the PCM extractor's input.
			return ( FALSE );
		}
	}

	*packet += 4 + header;
	*length -= 4 + header;

	if ( ! ( flags & 4 ) )
	{
		*control = 0;
	}

	if ( ! ( flags & 2 ) )
	{
		*length = 0;
	}

	return ( TRUE );
}

// --

S32
AV_AudioFile( int argc, char **argv )
{
	const U8 *next;
	const U8 *packet;
	U8 *data;
	U8 *pcm;
	U32 size;
	U32 length;
	U32 slot;
	U32 control;
	U32 prefix;
	U32 lost;
	S32 extended;
	S32 result;

	control = 0;
	extended = argc > 5;

	if ( ( argc < 5 ) || ( argc > 7 ) || ( ! AV_Number( argv[4], 4096, &slot ) ) || ( ! slot ) ||
		( ( extended ) && ( strcmp( argv[5], "extended-clear" ) ) ) ||
		( ( argc == 7 ) && ( ! AV_Number( argv[6], 4096, &control ) ) ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	data = AV_Load( argv[2], &size, AV_CAPTURE_LIMIT );

	if ( ! data )
	{
		return ( USB2_AV_IO_ERROR );
	}

	next = data;
	pcm = data;
	lost = 0;
	result = USB2_AV_OK;

	while ( size )
	{
		if ( ! Record( &next, &size, &packet, &length ) )
		{
			result = USB2_AV_BAD_RESPONSE;
			break;
		}

		if ( length == USB2_ISO_PACKET_ERROR )
		{
			lost++;
			continue;
		}

		if ( ! length )
		{
			continue;
		}

		prefix = control;

		if ( ( ( extended ) && ( ! ExtendedAudio( &packet, &length, &prefix ) ) ) ||
			( length % ( slot + prefix ) ) )
		{
			result = USB2_AV_BAD_RESPONSE;
			break;
		}

		while ( length )
		{
			memmove( pcm, packet + prefix, slot );

			pcm += slot;
			packet += slot + prefix;
			length -= slot + prefix;
		}
	}

	if ( ( ! result ) && ( ! AV_Save( argv[3], data, pcm - data ) ) )
	{
		result = USB2_AV_IO_ERROR;
	}

	free( data );

	if ( ( ! result ) && ( lost ) )
	{
		fprintf( stderr, "%u audio intervals lost. The PCM file omits those intervals.\n", (unsigned) lost );

		result = USB2_AV_DISCONTINUITY;
	}

	return ( result );
}

// --

S32
AV_VideoFiles( int argc, char **argv )
{
	const U8 *next;
	const U8 *packet;
	U8 *data;
	U8 *frame;
	char *path;
	U32 size;
	U32 length;
	U32 frame_bytes;
	U32 sip_bytes;
	U32 received;
	U32 payload;
	U32 serial;
	U32 saved;
	U32 flags;
	U32 sequence;
	U32 lost;
	U8 frame_id;
	S32 frame_id_valid;
	S32 synced;
	S32 result;

	if ( ( argc != 6 ) || ( ! AV_Number( argv[4], AV_FRAME_LIMIT, &frame_bytes ) ) || ( ! frame_bytes ) ||
		( ! AV_Number( argv[5], 49152 - AV_VIDEO_HEADER, &sip_bytes ) ) || ( ! sip_bytes ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	data = AV_Load( argv[2], &size, AV_CAPTURE_LIMIT );

	if ( ! data )
	{
		return ( USB2_AV_IO_ERROR );
	}

	frame = malloc( frame_bytes );

	path = malloc( strlen( argv[3] ) + sizeof( ".000000.raw" ) );

	result = USB2_AV_NO_MEMORY;

	if ( ( ! frame ) || ( ! path ) )
	{
		goto bailout;
	}

	next = data;
	received = 0;
	serial = 0;
	saved = 0;
	sequence = 0;
	frame_id = 0;
	frame_id_valid = FALSE;
	lost = 0;
	synced = FALSE;
	result = USB2_AV_OK;

	while ( size )
	{
		if ( ! Record( &next, &size, &packet, &length ) )
		{
			result = USB2_AV_BAD_RESPONSE;
			goto bailout;
		}

		if ( ! length )
		{
			if ( synced )
			{
				lost++;
			}

			synced = FALSE;
			continue;
		}

		if ( ( length == USB2_ISO_PACKET_ERROR ) || ( length < AV_VIDEO_HEADER ) )
		{
			synced = FALSE;
			lost++;
			continue;
		}

		flags = Word( packet );

		if ( ( flags & ~0x1bU ) || ( packet[3] ) )
		{
			// Do not treat protected packets or unknown layouts as video samples.
			synced = FALSE;
			lost++;
			continue;
		}

		if ( flags & 1 )
		{
			if ( synced )
			{
				lost++;
			}

			serial++;
			received = 0;
			sequence = 0;
			synced = TRUE;
			frame_id = packet[2];
			frame_id_valid = ( flags & 2 ) != 0;
		}

		if ( ! synced )
		{
			continue;
		}

		payload = frame_bytes - received;

		if ( payload > sip_bytes )
		{
			payload = sip_bytes;
		}

		if ( ( length != AV_VIDEO_HEADER + ( ( payload + 15U ) & ~15U ) ) ||
			( ( flags & 0x10 ) && ( Word( packet + 16 ) != sequence ) ) ||
			( ( frame_id_valid ) && ( flags & 2 ) && ( packet[2] != frame_id ) ) )
		{
			synced = FALSE;
			lost++;
			continue;
		}

		memcpy( frame + received, packet + AV_VIDEO_HEADER, payload );

		received += payload;
		sequence = ( sequence + 1 ) & 0xffff;

		if ( received == frame_bytes )
		{
			sprintf( path, "%s.%06u.raw", argv[3], (unsigned) serial );

			if ( ! AV_Save( path, frame, frame_bytes ) )
			{
				result = USB2_AV_IO_ERROR;
				goto bailout;
			}

			saved++;
			synced = FALSE;
		}
	}

	printf( "%u complete video frames saved.\n", (unsigned) saved );

	if ( ( ! saved ) || ( lost ) || ( synced ) )
	{
		result = USB2_AV_DISCONTINUITY;
	}

bailout:
	free( path );

	free( frame );

	free( data );

	return ( result );
}

// --
