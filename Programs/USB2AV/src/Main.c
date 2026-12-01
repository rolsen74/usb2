
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dos.h>
#include <proto/exec.h>
#include <interfaces/usb2av.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --

#define AV_LIST_CAPACITY 32

static const char *const ResultNames[] =
{
	"success",
	"AV function is no longer connected",
	"invalid control parameters",
	"out of memory",
	"control transfer failed",
	"invalid response",
	"device rejected the control",
	"response exceeded the output buffer"
};

// --

static S32
Number( const char *text, U32 limit, U32 *value )
{
	char *end;
	unsigned long number;

	errno = 0;
	number = strtoul( text, &end, ( text[0] == '0' && ( text[1] == 'x' || text[1] == 'X' ) ) ? 16 : 10 );

	if ( ( errno ) || ( text == end ) || ( *end ) || ( number > limit ) ||
		( text[strspn( text, " \t\r\n\v\f" )] == '-' ) )
	{
		return ( FALSE );
	}

	*value = number;

	return ( TRUE );
}

// --

static void
Usage( void )
{
	puts( "USB2AV list\n"
		"USB2AV description DEVICE FILE\n"
		"USB2AV get DEVICE ENTITY SELECTOR FILE [REQUESTFILE] [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV get-next DEVICE ENTITY SELECTOR FILE [REQUESTFILE] [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV set DEVICE ENTITY SELECTOR FILE [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV set-next DEVICE ENTITY SELECTOR FILE [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV commit DEVICE [--synchronized]\n"
		"USB2AV capture DEVICE INTERFACE ALTERNATE PACKETS FILE" );
}

// --

static S32
Save( const char *path, const U8 *data, U32 length )
{
	FILE *file;

	S32 written;

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, length, file ) == length;

	return ( ( fclose( file ) == 0 ) && ( written ) );
}

// --

static U8 *
Load( const char *path, U32 *size )
{
	FILE *file;

	U8 *bytes;
	long length;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( NULL );
	}

	bytes = NULL;

	if ( ! fseek( file, 0, SEEK_END ) )
	{
		length = ftell( file );

		if ( ( length >= 0 ) && ( (unsigned long) length <= USB2_AV_MAX_PAYLOAD ) &&
			( ! fseek( file, 0, SEEK_SET ) ) )
		{
			bytes = malloc( length ? length : 1 );

			if ( bytes )
			{
				if ( fread( bytes, 1, length, file ) == (size_t) length )
				{
					*size = length;
				}
				else
				{
					free( bytes );

					bytes = NULL;
				}
			}
		}
	}

	fclose( file );

	return ( bytes );
}

// --

static S32
Report( S32 result )
{
	if ( result )
	{
		fprintf( stderr, "USB2AV: %s.\n",
			(unsigned) result < sizeof( ResultNames ) / sizeof( ResultNames[0] ) ? ResultNames[result] : "unknown error" );
	}

	return ( result );
}

// --

static S32
ReadDescription( struct USB2AVIFace *av, const struct USB2_AVInfo *target, const char *path )
{
	struct USB2_AVCommand command;

	U8 info[8];
	U8 *xml;
	U32 actual;
	U32 size;
	S32 result;

	command = (struct USB2_AVCommand) { .Entity = 1, .Selector = 1, .Type = USB2_AV_GET, .Property = USB2_AV_CURRENT };

	result = av->Control( target, &command, NULL, 0, info, sizeof( info ), &actual );

	if ( ( result ) || ( actual != sizeof( info ) ) )
	{
		return ( Report( result ? result : USB2_AV_BAD_RESPONSE ) );
	}

	size = info[0] | ( (U32) info[1] << 8 ) | ( (U32) info[2] << 16 ) | ( (U32) info[3] << 24 );

	if ( ( ! size ) || ( size > USB2_AV_MAX_PAYLOAD ) )
	{
		return ( Report( USB2_AV_BAD_RESPONSE ) );
	}

	xml = malloc( size );

	if ( ! xml )
	{
		return ( Report( USB2_AV_NO_MEMORY ) );
	}

	command.Selector = 2;

	result = av->Control( target, &command, NULL, 0, xml, size, &actual );

	if ( ( ! result ) && ( actual != size ) )
	{
		result = USB2_AV_BAD_RESPONSE;
	}

	if ( ( ! result ) && ( ! Save( path, xml, size ) ) )
	{
		perror( path );

		result = USB2_AV_IO_ERROR;
	}

	free( xml );

	return ( Report( result ) );
}

// --

static S32
RunControl( struct USB2AVIFace *av, const struct USB2_AVInfo *target, int argc, char **argv, S32 get, U8 property )
{
	struct USB2_AVCommand command;

	U8 *input;
	U8 *output;
	U32 size;
	U32 actual;
	U32 entity;
	U32 selector;
	U32 input_pin;
	U32 input_channel;
	U32 output_channel;
	U32 capacity;
	S32 result;

	input_pin = 0;
	input_channel = 0;
	output_channel = 0;

	if ( ( argc == 10 ) || ( ( get ) && ( argc == 11 ) ) )
	{
		if ( ( strcmp( argv[argc - 4], "--address" ) ) ||
			( ! Number( argv[argc - 3], 65535, &input_pin ) ) ||
			( ! Number( argv[argc - 2], 65535, &input_channel ) ) ||
			( ! Number( argv[argc - 1], 65535, &output_channel ) ) )
		{
			Usage();

			return ( USB2_AV_BAD_ARGUMENT );
		}

		argc -= 4;
	}

	if ( ( ( argc != 6 ) && ( ( ! get ) || ( argc != 7 ) ) ) ||
		( ! Number( argv[3], 65535, &entity ) ) || ( ! entity ) ||
		( ! Number( argv[4], 65535, &selector ) ) )
	{
		Usage();

		return ( USB2_AV_BAD_ARGUMENT );
	}

	command = (struct USB2_AVCommand) { .Entity = entity, .Selector = selector,
		.InputPin = input_pin, .InputChannel = input_channel, .OutputChannel = output_channel,
		.Type = get ? USB2_AV_GET : USB2_AV_SET, .Property = property };
	size = 0;
	input = NULL;

	if ( ( ! get ) || ( argc == 7 ) )
	{
		input = Load( get ? argv[6] : argv[5], &size );

		if ( ! input )
		{
			fprintf( stderr, "USB2AV: could not read the control payload file.\n" );

			return ( USB2_AV_IO_ERROR );
		}
	}

	capacity = get ? USB2_AV_MAX_PAYLOAD : 0;
	output = NULL;
	result = USB2_AV_OK;

	if ( get )
	{
		output = malloc( capacity );

		if ( ! output )
		{
			result = USB2_AV_NO_MEMORY;
		}
	}

	if ( ! result )
	{
		result = av->Control( target, &command, input, size, output, capacity, &actual );
	}

	if ( ( ! result ) && ( get ) && ( ! Save( argv[5], output, actual ) ) )
	{
		perror( argv[5] );

		result = USB2_AV_IO_ERROR;
	}

	free( output );

	free( input );

	return ( Report( result ) );
}

// --

static S32
Capture( struct USB2AVIFace *av, const struct USB2_AVInfo *target, int argc, char **argv )
{
	U8 *data;
	U32 interface;
	U32 alternate;
	U32 packets;
	U32 capacity;
	U32 actual;
	S32 result;

	if ( ( argc != 7 ) || ( ! Number( argv[3], 255, &interface ) ) ||
		( ! Number( argv[4], 255, &alternate ) ) || ( ! alternate ) ||
		( ! Number( argv[5], USB2_AV_MAX_CAPTURE_PACKETS, &packets ) ) || ( ! packets ) )
	{
		Usage();

		return ( USB2_AV_BAD_ARGUMENT );
	}

	capacity = packets * ( 3072U + 2 );

	data = malloc( capacity );

	if ( ! data )
	{
		return ( Report( USB2_AV_NO_MEMORY ) );
	}

	result = av->Capture( target, interface, alternate, packets, data, capacity, &actual );

	if ( ( ! result ) && ( ! Save( argv[6], data, actual ) ) )
	{
		perror( argv[6] );

		result = USB2_AV_IO_ERROR;
	}

	free( data );

	return ( Report( result ) );
}

// --

static S32
Run( struct USB2AVIFace *av, int argc, char **argv )
{
	struct USB2_AVInfo entries[AV_LIST_CAPACITY];

	U32 count;
	U32 index;

	count = av->GetFunctions( entries, AV_LIST_CAPACITY );

	if ( ! count )
	{
		puts( "No bound USB Audio/Video functions found." );

		return ( RETURN_WARN );
	}

	count = count > AV_LIST_CAPACITY ? AV_LIST_CAPACITY : count;

	if ( ( argc == 1 ) || ( ( argc == 2 ) && ( ! strcmp( argv[1], "list" ) ) ) )
	{
		for ( index = 0; index < count; index++ )
		{
			printf( "%u  %04X:%04X  AVControl interface %u\n", (unsigned) index,
				(unsigned) entries[index].VendorID, (unsigned) entries[index].ProductID,
				(unsigned) entries[index].InterfaceNumber );
		}

		return ( RETURN_OK );
	}

	if ( ( argc < 3 ) || ( ! Number( argv[2], count - 1, &index ) ) )
	{
		Usage();

		return ( RETURN_FAIL );
	}

	if ( ( argc == 4 ) && ( ! strcmp( argv[1], "description" ) ) )
	{
		return ( ReadDescription( av, &entries[index], argv[3] ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( ! strcmp( argv[1], "get" ) ) || ( ! strcmp( argv[1], "set" ) ) )
	{
		return ( RunControl( av, &entries[index], argc, argv, ! strcmp( argv[1], "get" ),
			USB2_AV_CURRENT ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ! strcmp( argv[1], "get-next" ) )
	{
		return ( RunControl( av, &entries[index], argc, argv, TRUE, USB2_AV_NEXT ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ! strcmp( argv[1], "set-next" ) )
	{
		return ( RunControl( av, &entries[index], argc, argv, FALSE, USB2_AV_NEXT ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( ! strcmp( argv[1], "commit" ) ) &&
		( ( argc == 3 ) || ( ( argc == 4 ) && ( ! strcmp( argv[3], "--synchronized" ) ) ) ) )
	{
		struct USB2_AVCommand command;

		U8 parameters[4];
		S32 result;

		command = (struct USB2_AVCommand) { .Entity = 1, .Selector = 3, .Type = USB2_AV_SET, .Property = USB2_AV_CURRENT };

		memset( parameters, 0, sizeof( parameters ) );

		parameters[0] = argc == 4 ? 1 : 0;

		result = av->Control( &entries[index], &command, parameters, sizeof( parameters ), NULL, 0, NULL );

		return ( Report( result ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ! strcmp( argv[1], "capture" ) )
	{
		return ( Capture( av, &entries[index], argc, argv ) ? RETURN_FAIL : RETURN_OK );
	}

	Usage();

	return ( RETURN_FAIL );
}

// --

int
main( int argc, char **argv )
{
	struct Library *base;
	struct USB2AVIFace *av;

	S32 result;

	if ( ( argc == 2 ) && ( ! strcmp( argv[1], "--help" ) ) )
	{
		Usage();

		return ( RETURN_OK );
	}

	base = OpenLibrary( USB2_AV_DRIVER, 1 );

	if ( ! base )
	{
		base = OpenLibrary( "LIBS:USB2/" USB2_AV_DRIVER, 1 );
	}

	if ( ! base )
	{
		fputs( "Could not open LIBS:USB2/" USB2_AV_DRIVER ".\n", stderr );

		return ( RETURN_FAIL );
	}

	av = (PTR) GetInterface( base, USB2_AV_INTERFACE, 1, NULL );
	result = RETURN_FAIL;

	if ( av )
	{
		result = Run( av, argc, argv );

		DropInterface( (PTR) av );
	}

	CloseLibrary( base );

	return ( result );
}

// --
