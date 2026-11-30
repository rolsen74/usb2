
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define CBAF_GET_INFO 0x01
#define CBAF_GET_REQUEST 0x02
#define CBAF_SET_RESPONSE 0x03
#define CBAF_INFO_HEADER 5U
#define CBAF_INFO_ENTRY 10U
#define CBAF_READ ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define CBAF_WRITE ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )

// --

static U32
Word( const U8 *bytes )
{
	return ( bytes[0] | ( (U32) bytes[1] << 8 ) );
}

// --

static U32
Long( const U8 *bytes )
{
	return ( Word( bytes ) | ( Word( bytes + 2 ) << 16 ) );
}

// --

static S32
ValidResponse( const U8 *entry, const U8 *bytes, U32 size )
{
	U32 offset;
	U32 length;

	if ( ( size < 12 ) || ( Word( bytes ) ) || ( Word( bytes + 2 ) != 2 ) ||
		( Word( bytes + 4 ) != Word( entry + 2 ) ) || ( Word( bytes + 6 ) != 1 ) ||
		( Word( bytes + 8 ) != 2 ) || ( Word( bytes + 10 ) != Word( entry + 4 ) ) )
	{
		return ( FALSE );
	}

	for ( offset = 12; size - offset >= 4; offset += length + 4 )
	{
		length = Word( bytes + offset + 2 );

		if ( length > size - offset - 4 )
		{
			return ( FALSE );
		}

		if ( ( Word( bytes + offset ) == 2 ) && ( ( length != 4 ) || ( Long( bytes + offset + 4 ) != size ) ) )
		{
			return ( FALSE );
		}
	}

	return ( offset == size );
}

// --

static S32
Transfer( struct USB2_Register *reg, U16 interface, const U8 *entry, S32 read, const char *path )
{
	FILE *file;

	U8 *bytes;
	volatile U8 *clear;
	U16 value;
	U32 size;
	U32 limit;
	U32 index;
	S32 actual;
	S32 result;

	limit = Long( entry + 6 );
	value = ( (U16) entry[0] << 8 ) | ( read ? 0 : 1 );

	if ( ( read ) && ( ( ! limit ) || ( limit > LEGACY_LIMIT ) ) )
	{
		return ( FALSE );
	}

	bytes = malloc( read ? limit : LEGACY_LIMIT + 1 );

	if ( ! bytes )
	{
		return ( FALSE );
	}

	result = FALSE;

	if ( read )
	{
		actual = Legacy_Control( reg, CBAF_READ, CBAF_GET_REQUEST, value, interface, bytes, limit );

		if ( actual >= 0 )
		{
			file = fopen( path, "wb" );

			if ( file )
			{
				size = fwrite( bytes, 1, actual, file );

				result = ( fclose( file ) == 0 ) && ( size == (U32) actual );
			}
		}
	}
	else
	{
		file = fopen( path, "rb" );

		if ( file )
		{
			size = fread( bytes, 1, LEGACY_LIMIT + 1, file );
			actual = ferror( file );

			fclose( file );

			if ( ( ! actual ) && ( size <= LEGACY_LIMIT ) && ( ValidResponse( entry, bytes, size ) ) )
			{
				result = Legacy_Control( reg, CBAF_WRITE, CBAF_SET_RESPONSE, value, interface, bytes, size ) == (S32) size;
			}

			clear = bytes;

			for ( index = 0; index < size; index++ )
			{
				clear[index] = 0;
			}
		}
	}

	free( bytes );

	return ( result );
}

// --

S32
Legacy_CBAF( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U8 info[CBAF_INFO_HEADER + 255 * CBAF_INFO_ENTRY];
	const U8 *entry;
	U16 interface;
	U32 offset;
	U32 index;
	S32 read;
	S32 size;

	interface = target->Interface.IFC_Num;
	index = 0;
	read = FALSE;

	if ( argc )
	{
		read = ! strcmp( argv[0], "get" );

		if ( ( argc != 3 ) || ( ( ! read ) && ( strcmp( argv[0], "send" ) ) ) ||
			( ! Legacy_Number( argv[1], 255, &index ) ) )
		{
			return ( FALSE );
		}
	}

	size = Legacy_Control( reg, CBAF_READ, CBAF_GET_INFO, 0, interface, info, sizeof( info ) );

	if ( ( size < (S32) CBAF_INFO_HEADER ) || ( Word( info ) > (U32) size ) ||
		( Word( info ) != CBAF_INFO_HEADER + info[2] * CBAF_INFO_ENTRY ) )
	{
		return ( FALSE );
	}

	for ( offset = CBAF_INFO_HEADER; offset < Word( info ); offset += CBAF_INFO_ENTRY )
	{
		entry = info + offset;

		if ( ! argc )
		{
			printf( "Data index %u, type %04X, subtype %04X, request bytes %u\n",
				(unsigned) entry[0], (unsigned) Word( entry + 2 ), (unsigned) Word( entry + 4 ),
				(unsigned) Long( entry + 6 ) );
		}
		else if ( entry[0] == index )
		{
			return ( Transfer( reg, interface, entry, read, argv[2] ) );
		}
	}

	return ( ! argc );
}

// --
