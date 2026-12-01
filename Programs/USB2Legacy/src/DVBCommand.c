
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DVB.h"

// --

static S32
DecodeLength( const U8 *data, U32 size, U32 *length )
{
	U32 count;
	U32 idx;

	if ( ! size )
	{
		return ( 0 );
	}

	if ( data[0] < 0x80 )
	{
		*length = data[0];

		return ( 1 );
	}

	count = data[0] & 0x7f;

	if ( ( ! count ) || ( count > 3 ) || ( count >= size ) )
	{
		return ( 0 );
	}

	*length = 0;

	for ( idx = 1; idx <= count; idx++ )
	{
		*length = ( *length << 8 ) | data[idx];
	}

	return ( count + 1 );
}

// --

S32
Legacy_DVBDecode( const U8 *data, U32 size, struct DVBMessage *message )
{
	const U8 *apdu;

	U32 length;
	U32 offset;
	S32 length_bytes;

	if ( size < 2 )
	{
		return ( FALSE );
	}

	length_bytes = DecodeLength( data + 1, size - 1, &length );

	if ( ( ! length_bytes ) || ( length > size - 1 - length_bytes ) )
	{
		return ( FALSE );
	}

	offset = 1 + length_bytes + length;
	message->Tag = data[0];
	message->Body = data + 1 + length_bytes;

	switch ( data[0] )
	{
		case DVB_SESSION:
		{
			if ( ( length != 2 ) || ( size - offset < 4 ) )
			{
				return ( FALSE );
			}

			apdu = data + offset;
			offset += 3;

			length_bytes = DecodeLength( data + offset, size - offset, &length );

			if ( ( ! length_bytes ) || ( length != size - offset - length_bytes ) )
			{
				return ( FALSE );
			}

			message->APDU = ( (U32) apdu[0] << 16 ) | ( (U32) apdu[1] << 8 ) | apdu[2];
			message->Payload = data + offset + length_bytes;
			message->PayloadSize = length;

			return ( TRUE );
		}
		case DVB_OPEN_REQUEST:
			return ( ( length == 4 ) && ( offset == size ) );
		case DVB_OPEN_RESPONSE:
			return ( ( length == 7 ) && ( offset == size ) );
		case DVB_CLOSE_REQUEST:
			return ( ( length == 2 ) && ( offset == size ) );
		case DVB_CLOSE_RESPONSE:
			return ( ( length == 3 ) && ( offset == size ) );
		default:
			return ( FALSE );
	}
}

// --

S32
Legacy_DVBWrite( struct USB2_EPResource *resource, U8 *data, U32 size )
{
	resource->IORequests[0]->io_AddZeroPackets = TRUE;

	return ( Legacy_BulkTransfer( resource, data, size, FALSE ) == (S32) size );
}

// --

static S32
Transfer( struct USB2_EPResource *resource, U8 *buffer, const char *path, S32 read )
{
	struct DVBMessage message;

	FILE *file;

	U32 length;
	U32 written;
	S32 actual;
	S32 valid;

	if ( read )
	{
		actual = Legacy_BulkTransfer( resource, buffer, LEGACY_LIMIT + resource->EndPointMax, TRUE );

		if ( ( actual <= 0 ) || ( (U32) actual > LEGACY_LIMIT ) ||
			( ! Legacy_DVBDecode( buffer, actual, & message ) ) )
		{
			return ( FALSE );
		}

		file = fopen( path, "wb" );

		if ( ! file )
		{
			return ( FALSE );
		}

		written = fwrite( buffer, 1, actual, file );

		return ( ( fclose( file ) == 0 ) && ( written == (U32) actual ) );
	}

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	length = fread( buffer, 1, LEGACY_LIMIT + 1, file );
	valid = ! ferror( file );

	fclose( file );

	if ( ( ! valid ) || ( length > LEGACY_LIMIT ) || ( ! Legacy_DVBDecode( buffer, length, & message ) ) )
	{
		return ( FALSE );
	}

	return ( Legacy_DVBWrite( resource, buffer, length ) );
}

// --

S32
Legacy_DVBCI( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;

	U8 *buffer;
	U8 endpoint;
	S32 read;
	S32 result;

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "profile" ) ) )
	{
		return ( Legacy_DVBProfile( reg, target, DVB_PROFILE_RESOURCES ) );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "application-info" ) ) )
	{
		return ( Legacy_DVBProfile( reg, target, DVB_PROFILE_APPLICATION ) );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "ca-info" ) ) )
	{
		return ( Legacy_DVBProfile( reg, target, DVB_PROFILE_CA_INFO ) );
	}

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

	result = FALSE;

	buffer = malloc( LEGACY_LIMIT + resource->EndPointMax );

	if ( buffer )
	{
		result = Transfer( resource, buffer, argv[1], read );

		free( buffer );
	}

	USB2_EPRes_Release( resource );

	return ( result );
}

// --
