
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"
#include <stdio.h>

// --

static U16
Word( const U8 *data )
{
	return ( (U16) data[0] | ( (U16) data[1] << 8 ) );
}

// --

BOOL
DFU_CheckImage( const U8 *image, U32 size, U16 vendor, U16 product, U32 *payload )
{
	const U8 *suffix;
	U16 fileVendor;
	U16 fileProduct;
	U32 expected;
	U32 crc;
	U32 index;
	U32 bit;

	if ( size <= 16 )
	{
		return ( FALSE );
	}

	suffix = image + size - 16;
	fileVendor = Word( suffix + 4 );
	fileProduct = Word( suffix + 2 );

	if ( ( suffix[8] != 'U' ) || ( suffix[9] != 'F' ) || ( suffix[10] != 'D' ) ||
		( suffix[11] != 16 ) || ( ( Word( suffix + 6 ) != 0x0100 ) && ( Word( suffix + 6 ) != 0x0110 ) ) ||
		( ( fileVendor != 0xffff ) && ( ( fileVendor != vendor ) ||
			( ( fileProduct != 0xffff ) && ( fileProduct != product ) ) ) ) )
	{
		return ( FALSE );
	}

	expected = (U32) Word( suffix + 12 ) | ( (U32) Word( suffix + 14 ) << 16 );
	crc = 0xffffffffU;

	for( index = 0; index < size - 4; index++ )
	{
		crc ^= image[index];

		for( bit = 0; bit < 8; bit++ )
		{
			crc = ( crc >> 1 ) ^ ( ( crc & 1 ) ? 0xedb88320U : 0 );
		}
	}

	if ( crc != expected )
	{
		return ( FALSE );
	}

	*payload = size - 16;

	return ( TRUE );
}

// --

U8 *
DFU_LoadImage( struct DFUTarget *target, const char *path, U32 *payload )
{
	FILE *file;
	U8 *image;
	long size;

	image = NULL;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( NULL );
	}

	if ( fseek( file, 0, SEEK_END ) == 0 )
	{
		size = ftell( file );

		if ( ( size > 16 ) && ( size <= 64 * 1024 * 1024 ) && ( fseek( file, 0, SEEK_SET ) == 0 ) )
		{
			image = AllocVecTags( size, TAG_END );

			if ( ( image ) && ( ( fread( image, 1, size, file ) != (size_t) size ) ||
				( ! DFU_CheckImage( image, size, LE_SWAP16( target->Device.VendorID ),
					LE_SWAP16( target->Device.DeviceID ), payload ) ) ) )
			{
				FreeVec( image );

				image = NULL;
			}
		}
	}

	fclose( file );

	return ( image );
}

// --
