
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define MCTP_DMTF_HIGH 0x1a
#define MCTP_DMTF_LOW 0xb4
#define MCTP_USB_HEADER 4
#define MCTP_PACKET_MIN 5
#define MCTP_MAX_FRAME 255
#define MCTP_USB_PACKET 512

// --

static S32
ValidFrames( const U8 *data, U32 size )
{
	U32 offset;
	U32 length;
	U8 destination;

	offset = 0;
	destination = 0;

	while ( size - offset >= MCTP_USB_HEADER + MCTP_PACKET_MIN )
	{
		length = data[offset + 3];

		if ( ( data[offset] != MCTP_DMTF_HIGH ) || ( data[offset + 1] != MCTP_DMTF_LOW ) ||
			( length < MCTP_USB_HEADER + MCTP_PACKET_MIN ) || ( length > size - offset ) ||
			( ( data[offset + 4] & 15 ) != 1 ) )
		{
			return ( FALSE );
		}

		if ( ! offset )
		{
			destination = data[offset + 5];
		}
		else if ( destination != data[offset + 5] )
		{
			return ( FALSE );
		}

		offset += length;
	}

	return ( ( offset ) && ( offset == size ) );
}

// --

static S32
Send( struct USB2_EPResource *resource, const char *path )
{
	FILE *file;

	U8 data[MCTP_MAX_FRAME + 1];
	U32 length;
	S32 valid;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	length = fread( data + MCTP_USB_HEADER, 1, sizeof( data ) - MCTP_USB_HEADER, file );
	valid = ! ferror( file );

	fclose( file );

	if ( ( ! valid ) || ( length < MCTP_PACKET_MIN ) || ( length > MCTP_MAX_FRAME - MCTP_USB_HEADER ) ||
		( data[MCTP_USB_HEADER] != 1 ) )
	{
		return ( FALSE );
	}

	length += MCTP_USB_HEADER;
	data[0] = MCTP_DMTF_HIGH;
	data[1] = MCTP_DMTF_LOW;
	data[2] = 0;
	data[3] = length;

	return ( Legacy_BulkTransfer( resource, data, length, FALSE ) == (S32) length );
}

// --

static S32
Receive( struct USB2_EPResource *resource, const char *path )
{
	FILE *file;

	U8 data[MCTP_USB_PACKET];
	S32 actual;
	U32 written;

	actual = Legacy_BulkTransfer( resource, data, sizeof( data ), TRUE );

	if ( ( actual <= 0 ) || ( ! ValidFrames( data, actual ) ) )
	{
		return ( FALSE );
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, actual, file );

	return ( ( fclose( file ) == 0 ) && ( written == (U32) actual ) );
}

// --

S32
Legacy_MCTP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;

	U8 endpoint;
	S32 read;
	S32 result;

	if ( argc != 2 )
	{
		return ( FALSE );
	}

	read = ! strcmp( argv[0], "receive" );

	if ( ( ! read ) && ( strcmp( argv[0], "send" ) ) )
	{
		return ( FALSE );
	}

	endpoint = read ? target->Inputs[0] : target->Outputs[0];

	resource = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, endpoint );

	if ( ! resource )
	{
		return ( FALSE );
	}

	result = ( resource->EndPointMax == MCTP_USB_PACKET ) &&
		( ( read ) ? Receive( resource, argv[1] ) : Send( resource, argv[1] ) );

	USB2_EPRes_Release( resource );

	return ( result );
}

// --
