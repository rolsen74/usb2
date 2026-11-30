
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

S32
Legacy_DVBCI_Association( const struct LegacyTarget *target )
{
	U8 *config;
	U8 *desc;
	U32 size;
	U32 offset;
	U32 length;
	U32 number;
	S32 found;

	number = target->Interface.IFC_Num;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	found = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( ( desc[1] == DSCTYPE_Interface_Association ) && ( length >= 8 ) &&
			( desc[4] == USBCLASS_Miscellaneous ) && ( desc[5] == 7 ) && ( desc[6] == 1 ) &&
			( number >= desc[2] ) && ( number < (U32) desc[2] + desc[3] ) )
		{
			found = TRUE;

			break;
		}
	}

	free( config );

	return ( found );
}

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

static S32
ValidSession( const U8 *data, U32 size )
{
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

	switch ( data[0] )
	{
		case 0x90:
		{
			if ( ( length != 2 ) || ( size - offset < 4 ) )
			{
				return ( FALSE );
			}

			offset += 3;

			length_bytes = DecodeLength( data + offset, size - offset, &length );

			return ( ( length_bytes ) && ( length == size - offset - length_bytes ) );
		}
		case 0x91:
			return ( ( length == 4 ) && ( offset == size ) );
		case 0x92:
			return ( ( length == 7 ) && ( offset == size ) );
		case 0x95:
			return ( ( length == 2 ) && ( offset == size ) );
		case 0x96:
			return ( ( length == 3 ) && ( offset == size ) );
		default:
			return ( FALSE );
	}
}

// --

static S32
Transfer( struct USB2_EPResource *resource, U8 *buffer, const char *path, S32 read )
{
	FILE *file;

	U32 length;
	U32 written;
	S32 actual;
	S32 valid;

	if ( read )
	{
		actual = Legacy_BulkTransfer( resource, buffer, LEGACY_LIMIT + resource->EndPointMax, TRUE );

		if ( ( actual <= 0 ) || ( (U32) actual > LEGACY_LIMIT ) || ( ! ValidSession( buffer, actual ) ) )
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

	if ( ( ! valid ) || ( length > LEGACY_LIMIT ) || ( ! ValidSession( buffer, length ) ) )
	{
		return ( FALSE );
	}

	resource->IORequests[0]->io_AddZeroPackets = TRUE;

	return ( Legacy_BulkTransfer( resource, buffer, length, FALSE ) == (S32) length );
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
