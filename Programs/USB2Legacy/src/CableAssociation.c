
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
#define CBAF_WUSB 1
#define CBAF_HOST_INFO 0
#define CBAF_ASSOCIATE 1
#define CBAF_ID_SIZE 16
#define CBAF_CONTEXT_SIZE 48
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

static void
PutWord( U8 *bytes, U16 value )
{
	bytes[0] = value;
	bytes[1] = value >> 8;
}

// --

static U8 *
Attribute( U8 *out, U16 type, U16 length )
{
	PutWord( out, type );

	PutWord( out + 2, length );

	return ( out + 4 );
}

// --

static U8 *
WordAttribute( U8 *out, U16 type, U16 value )
{
	out = Attribute( out, type, 2 );

	PutWord( out, value );

	return ( out + 2 );
}

// --

static U8 *
ResponseHeader( U8 *out, U16 subtype )
{
	out = WordAttribute( out, 0, CBAF_WUSB );

	return ( WordAttribute( out, 1, subtype ) );
}

// --

static S32
Nonzero( const U8 *data, U32 size )
{
	U32 index;

	for ( index = 0; index < size; index++ )
	{
		if ( data[index] )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static U16
DeviceBands( const U8 *reply, U32 size )
{
	U32 offset;
	U32 length;
	U16 bands;
	S32 haveBands;
	S32 haveCDID;

	if ( ( size < 8 ) || ( Word( reply ) != 2 ) || ( Word( reply + 2 ) != 4 ) ||
		( Long( reply + 4 ) != size ) )
	{
		return ( 0 );
	}

	bands = 0;
	haveBands = FALSE;
	haveCDID = FALSE;

	for ( offset = 8; size - offset >= 4; offset += 4 + length )
	{
		length = Word( reply + offset + 2 );

		if ( length > size - offset - 4 )
		{
			return ( 0 );
		}

		switch ( Word( reply + offset ) )
		{
			case 0x1001:
			{
				if ( ( haveCDID ) || ( length != CBAF_ID_SIZE ) )
				{
					return ( 0 );
				}

				haveCDID = TRUE;

				break;
			}

			case 0x1004:
			{
				if ( ( haveBands ) || ( length != 2 ) )
				{
					return ( 0 );
				}

				bands = Word( reply + offset + 4 );
				haveBands = TRUE;

				break;
			}
		}
	}

	return ( ( ( offset == size ) && ( haveCDID ) ) ? bands : 0 );
}

// --

static S32
ExchangeContext( struct USB2_Register *reg, U16 interface, const U8 *host, const U8 *assoc,
	const U8 *context, U16 bands )
{
	static const char name[] = "Amiga";

	U8 response[78];
	U8 *reply;
	U8 *next;
	U16 value;
	U16 common;
	U32 limit;
	S32 size;
	S32 ok;

	limit = Long( assoc + 6 );

	if ( ( limit < 8 ) || ( limit > LEGACY_LIMIT ) )
	{
		return ( FALSE );
	}

	reply = malloc( limit );

	if ( ! reply )
	{
		return ( FALSE );
	}

	ok = FALSE;

	next = ResponseHeader( response, CBAF_HOST_INFO );

	next = Attribute( next, 0x1000, CBAF_ID_SIZE );

	memcpy( next, context, CBAF_ID_SIZE );

	next = WordAttribute( next + CBAF_ID_SIZE, 8, 0x0409 );

	next = Attribute( next, 12, sizeof( name ) - 1 );

	memcpy( next, name, sizeof( name ) - 1 );

	size = next - response + sizeof( name ) - 1;
	value = ( (U16) host[0] << 8 ) | 1;

	if ( Legacy_Control( reg, CBAF_WRITE, CBAF_SET_RESPONSE, value, interface, response, size ) != size )
	{
		fputs( "The device rejected the Wireless USB host information.\n", stderr );

		goto bailout;
	}

	value = (U16) assoc[0] << 8;

	size = Legacy_Control( reg, CBAF_READ, CBAF_GET_REQUEST, value, interface, reply, limit );

	common = size > 0 ? DeviceBands( reply, size ) & bands : 0;

	if ( ! common )
	{
		fputs( "The device returned invalid information or has no common band groups.\n", stderr );

		goto bailout;
	}

	next = ResponseHeader( response, CBAF_ASSOCIATE );

	next = Attribute( next, 2, 4 );

	PutWord( next, sizeof( response ) );

	PutWord( next + 2, 0 );

	next = Attribute( next + 4, 0x1002, CBAF_CONTEXT_SIZE );

	memcpy( next, context, CBAF_CONTEXT_SIZE );

	WordAttribute( next + CBAF_CONTEXT_SIZE, 0x1004, bands );

	ok = Legacy_Control( reg, CBAF_WRITE, CBAF_SET_RESPONSE, value | 1, interface, response, sizeof( response ) ) == sizeof( response );

	if ( ok )
	{
		printf( "Wireless USB connection context accepted over the cable (bands $%04X).\n", (unsigned) common );
	}

bailout:
	for ( size = 0; size < (S32) sizeof( response ); size++ )
	{
		( (volatile U8 *) response )[size] = 0;
	}

	free( reply );

	return ( ok );
}

// --

static S32
Associate( struct USB2_Register *reg, U16 interface, const U8 *info, const char *path, U16 bands )
{
	const U8 *entry;
	const U8 *host;
	const U8 *assoc;
	FILE *file;

	U8 context[CBAF_CONTEXT_SIZE];
	U32 offset;
	S32 valid;

	host = NULL;
	assoc = NULL;

	for ( offset = CBAF_INFO_HEADER; offset < Word( info ); offset += CBAF_INFO_ENTRY )
	{
		entry = info + offset;

		if ( Word( entry + 2 ) != CBAF_WUSB )
		{
			continue;
		}

		switch ( Word( entry + 4 ) )
		{
			case CBAF_HOST_INFO:
			{
				if ( host )
				{
					return ( FALSE );
				}

				host = entry;

				break;
			}

			case CBAF_ASSOCIATE:
			{
				if ( assoc )
				{
					return ( FALSE );
				}

				assoc = entry;

				break;
			}
		}
	}

	if ( ( ! host ) || ( ! assoc ) || ( host[0] == assoc[0] ) )
	{
		fputs( "The device did not advertise both Wireless USB association requests.\n", stderr );

		return ( FALSE );
	}

	file = fopen( path, "rb" );

	if ( ! file )
	{
		perror( path );

		return ( FALSE );
	}

	valid = ( fread( context, 1, sizeof( context ), file ) == sizeof( context ) ) &&
		( fgetc( file ) == EOF ) && ( ! ferror( file ) ) && ( Nonzero( context, CBAF_ID_SIZE ) ) &&
		( Nonzero( context + CBAF_ID_SIZE, CBAF_ID_SIZE ) ) && ( Nonzero( context + 2 * CBAF_ID_SIZE, CBAF_ID_SIZE ) );

	fclose( file );

	if ( valid )
	{
		valid = ExchangeContext( reg, interface, host, assoc, context, bands );
	}
	else
	{
		fputs( "Supply a 48-byte connection context containing a CHID, CDID, and connection key.\n", stderr );
	}

	for ( offset = 0; offset < sizeof( context ); offset++ )
	{
		( (volatile U8 *) context )[offset] = 0;
	}

	return ( valid );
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
	S32 associate;
	S32 read;
	S32 size;

	interface = target->Interface.IFC_Num;
	index = 0;
	read = FALSE;

	associate = ( argc == 3 ) && ( ! strcmp( argv[0], "associate" ) );

	if ( associate )
	{
		if ( ( ! Legacy_Number( argv[2], 0xffff, &index ) ) || ( ! index ) )
		{
			return ( FALSE );
		}
	}
	else if ( argc )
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

	if ( associate )
	{
		return ( Associate( reg, interface, info, argv[1], index ) );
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
