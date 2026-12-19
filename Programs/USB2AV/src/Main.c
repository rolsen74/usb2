
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dos.h>
#include <proto/exec.h>
#include "Tool.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --

static const char *const ResultNames[] =
{
	"success",
	"AV function is no longer connected",
	"invalid arguments or unsupported stream settings",
	"out of memory",
	"USB transfer failed",
	"invalid response",
	"device rejected the control",
	"response exceeded the output buffer",
	"no pending event",
	"another stream is active",
	"cancelled",
	"isochronous continuity lost or unavailable",
	"could not return the function to a known state",
	"the device changed its stream or AV description"
};

// --

S32
AV_Number( const char *text, U32 limit, U32 *value )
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
		"USB2AV description DEVICE FILE | inspect DEVICE\n"
		"USB2AV watch DEVICE SECONDS\n"
		"USB2AV bulk-send DEVICE ENTITY PAYLOAD | bulk-receive DEVICE ENTITY SECONDS FILE\n"
		"USB2AV streams DEVICE INTERFACE\n"
		"USB2AV get DEVICE ENTITY SELECTOR FILE [REQUESTFILE] [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV get-next DEVICE ENTITY SELECTOR FILE [REQUESTFILE] [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV set DEVICE ENTITY SELECTOR FILE [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV set-next DEVICE ENTITY SELECTOR FILE [--address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL]\n"
		"USB2AV commit DEVICE [--synchronized]\n"
		"USB2AV capture DEVICE INTERFACE ALTERNATE PACKETS FILE\n"
		"USB2AV capture-mode DEVICE INTERFACE ENTITY MODE MINBYTES PACKETS FILE\n"
		"USB2AV playback DEVICE INTERFACE ALTERNATE PACKETS FILE\n"
		"USB2AV audio-pcm INPUT OUTPUT SLOTBYTES [extended-clear [CONTROLBYTES]]\n"
		"USB2AV video-frames INPUT PREFIX FRAMEBYTES PAYLOADBYTES" );
}

// --

S32
AV_Save( const char *path, const U8 *data, U32 length )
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

U8 *
AV_Load( const char *path, U32 *size, U32 limit )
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

		if ( ( length >= 0 ) && ( (unsigned long) length <= limit ) &&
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

S32
AV_Report( S32 result )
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
		return ( AV_Report( result ? result : USB2_AV_BAD_RESPONSE ) );
	}

	size = info[0] | ( (U32) info[1] << 8 ) | ( (U32) info[2] << 16 ) | ( (U32) info[3] << 24 );

	if ( ( ! size ) || ( size > USB2_AV_MAX_PAYLOAD ) )
	{
		return ( AV_Report( USB2_AV_BAD_RESPONSE ) );
	}

	xml = malloc( size );

	if ( ! xml )
	{
		return ( AV_Report( USB2_AV_NO_MEMORY ) );
	}

	command.Selector = 2;

	result = av->Control( target, &command, NULL, 0, xml, size, &actual );

	if ( ( ! result ) && ( actual != size ) )
	{
		result = USB2_AV_BAD_RESPONSE;
	}

	if ( ! result )
	{
		if ( path )
		{
			if ( ! AV_Save( path, xml, size ) )
			{
				perror( path );

				result = USB2_AV_IO_ERROR;
			}
		}
		else
		{
			printf( "AVDD %u bytes%s\n", (unsigned) size, info[4] & 1 ? ", refreshed" : "" );

			if ( ! AV_InspectXml( xml, size ) )
			{
				result = USB2_AV_BAD_RESPONSE;
			}
		}
	}

	free( xml );

	return ( AV_Report( result ) );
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
			( ! AV_Number( argv[argc - 3], 65535, &input_pin ) ) ||
			( ! AV_Number( argv[argc - 2], 65535, &input_channel ) ) ||
			( ! AV_Number( argv[argc - 1], 65535, &output_channel ) ) )
		{
			Usage();

			return ( USB2_AV_BAD_ARGUMENT );
		}

		argc -= 4;
	}

	if ( ( ( argc != 6 ) && ( ( ! get ) || ( argc != 7 ) ) ) ||
		( ! AV_Number( argv[3], 65535, &entity ) ) || ( ! entity ) ||
		( ! AV_Number( argv[4], 65535, &selector ) ) )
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
		input = AV_Load( get ? argv[6] : argv[5], &size, USB2_AV_MAX_PAYLOAD );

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

	if ( ( ! result ) && ( get ) && ( ! AV_Save( argv[5], output, actual ) ) )
	{
		perror( argv[5] );

		result = USB2_AV_IO_ERROR;
	}

	free( output );

	free( input );

	return ( AV_Report( result ) );
}

// --

static S32
StreamFiles( struct USB2AVIFace *av, const struct USB2_AVInfo *target, int argc, char **argv )
{
	struct USB2_AVStreamInfo info;

	U8 *data;
	U32 interface;
	U32 alternate;
	U32 entity;
	U32 mode;
	U32 minimum;
	U32 packets;
	U32 capacity;
	U32 actual;
	S32 result;
	S32 playback;
	S32 automatic;

	playback = ! strcmp( argv[1], "playback" );
	automatic = ! strcmp( argv[1], "capture-mode" );
	alternate = 0;
	entity = 0;
	mode = 0;
	minimum = 0;

	if ( ( argc != ( automatic ? 9 : 7 ) ) || ( ! AV_Number( argv[3], 255, &interface ) ) ||
		( ! AV_Number( argv[argc - 2], USB2_AV_MAX_CAPTURE_PACKETS, &packets ) ) || ( ! packets ) )
	{
		return ( AV_Report( USB2_AV_BAD_ARGUMENT ) );
	}

	if ( automatic )
	{
		if ( ( ! AV_Number( argv[4], 65535, &entity ) ) || ( ! entity ) ||
			( ! AV_Number( argv[5], 0xffffffffU, &mode ) ) || ( ! mode ) ||
			( ! AV_Number( argv[6], 49152, &minimum ) ) || ( ! minimum ) )
		{
			return ( AV_Report( USB2_AV_BAD_ARGUMENT ) );
		}
	}
	else if ( ( ! AV_Number( argv[4], 255, &alternate ) ) || ( ! alternate ) )
	{
		return ( AV_Report( USB2_AV_BAD_ARGUMENT ) );
	}

	if ( playback )
	{
		data = AV_Load( argv[argc - 1], &capacity, packets * ( 49152U + 2 ) );

		if ( ! data )
		{
			perror( argv[argc - 1] );

			return ( USB2_AV_IO_ERROR );
		}

		result = av->Playback( target, interface, alternate, packets, data, capacity, &actual );

		free( data );

		return ( AV_Report( result ) );
	}

	if ( automatic )
	{
		result = av->CaptureMode( target, interface, entity, mode, minimum, packets, NULL, 0, &capacity );

		if ( result != USB2_AV_SHORT_BUFFER )
		{
			return ( AV_Report( result ) );
		}
	}
	else
	{
		result = av->StreamInfo( target, interface, alternate, EPADR_Dir_In, &info );

		if ( result )
		{
			return ( AV_Report( result ) );
		}

		capacity = packets * ( info.SlotStride + 2 );
	}

	data = malloc( capacity );

	if ( ! data )
	{
		return ( AV_Report( USB2_AV_NO_MEMORY ) );
	}

	result = automatic ? av->CaptureMode( target, interface, entity, mode, minimum, packets, data, capacity, &actual ) :
		av->Capture( target, interface, alternate, packets, data, capacity, &actual );

	if ( ( result != USB2_AV_SHORT_BUFFER ) && ( actual ) && ( ! AV_Save( argv[argc - 1], data, actual ) ) )
	{
		perror( argv[argc - 1] );

		result = USB2_AV_IO_ERROR;
	}

	free( data );

	return ( AV_Report( result ) );
}

// --

static S32
ListStreams( struct USB2AVIFace *av, const struct USB2_AVInfo *target, const char *text )
{
	struct USB2_AVStreamInfo info;

	U32 number;
	U32 alternate;
	U32 direction;
	S32 result;

	if ( ! AV_Number( text, 255, &number ) )
	{
		return ( AV_Report( USB2_AV_BAD_ARGUMENT ) );
	}

	for ( alternate = 1; alternate <= 255; alternate++ )
	{
		for ( direction = EPADR_Dir_Out; direction <= EPADR_Dir_In; direction += EPADR_Dir_In )
		{
			result = av->StreamInfo( target, number, alternate, direction, &info );

			if ( ! result )
			{
				printf( "alt %u %s EP %02X %u bytes/interval bInterval %u entity %u\n",
					(unsigned) alternate, direction ? "IN" : "OUT", (unsigned) info.Endpoint,
					(unsigned) info.BytesPerInterval, (unsigned) info.Interval, (unsigned) info.Entity );
			}
			else if ( result != USB2_AV_BAD_ARGUMENT )
			{
				return ( AV_Report( result ) );
			}
		}
	}

	return ( USB2_AV_OK );
}

// --

static S32
Run( struct USB2AVIFace *av, int argc, char **argv )
{
	struct USB2_AVInfo *entries;
	struct USB2_AVInfo target;

	U32 count;
	U32 index;
	U32 total;
	U32 entity;
	U32 seconds;

	count = av->GetFunctions( NULL, 0 );

	if ( ! count )
	{
		puts( "No bound USB Audio/Video functions found." );

		return ( RETURN_WARN );
	}

	entries = calloc( count, sizeof( *entries ) );

	if ( ! entries )
	{
		return ( RETURN_FAIL );
	}

	total = av->GetFunctions( entries, count );
	count = total < count ? total : count;

	if ( ( argc == 1 ) || ( ( argc == 2 ) && ( ! strcmp( argv[1], "list" ) ) ) )
	{
		for ( index = 0; index < count; index++ )
		{
			printf( "%u  %04X:%04X  AVControl interface %u\n", (unsigned) index,
				(unsigned) entries[index].VendorID, (unsigned) entries[index].ProductID,
				(unsigned) entries[index].InterfaceNumber );
		}

		free( entries );

		return ( count ? RETURN_OK : RETURN_WARN );
	}

	if ( ( argc < 3 ) || ( ! count ) || ( ! AV_Number( argv[2], count - 1, &index ) ) )
	{
		free( entries );

		Usage();

		return ( RETURN_FAIL );
	}

	target = entries[index];

	free( entries );

	if ( ( argc == 3 ) && ( ! strcmp( argv[1], "inspect" ) ) )
	{
		return ( ReadDescription( av, &target, NULL ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 4 ) && ( ! strcmp( argv[1], "streams" ) ) )
	{
		return ( ListStreams( av, &target, argv[3] ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 4 ) && ( ! strcmp( argv[1], "watch" ) ) &&
		( AV_Number( argv[3], 3600, &seconds ) ) && ( seconds ) )
	{
		return ( AV_Watch( av, &target, seconds, 0, NULL ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 5 ) && ( ! strcmp( argv[1], "bulk-send" ) ) &&
		( AV_Number( argv[3], 65535, &entity ) ) && ( entity ) )
	{
		return ( AV_BulkSend( av, &target, entity, argv[4] ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 6 ) && ( ! strcmp( argv[1], "bulk-receive" ) ) &&
		( AV_Number( argv[3], 65535, &entity ) ) && ( entity ) &&
		( AV_Number( argv[4], 3600, &seconds ) ) && ( seconds ) )
	{
		return ( AV_Watch( av, &target, seconds, entity, argv[5] ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 4 ) && ( ! strcmp( argv[1], "description" ) ) )
	{
		return ( ReadDescription( av, &target, argv[3] ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( ! strcmp( argv[1], "get" ) ) || ( ! strcmp( argv[1], "set" ) ) )
	{
		return ( RunControl( av, &target, argc, argv, ! strcmp( argv[1], "get" ),
			USB2_AV_CURRENT ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ! strcmp( argv[1], "get-next" ) )
	{
		return ( RunControl( av, &target, argc, argv, TRUE, USB2_AV_NEXT ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ! strcmp( argv[1], "set-next" ) )
	{
		return ( RunControl( av, &target, argc, argv, FALSE, USB2_AV_NEXT ) ? RETURN_FAIL : RETURN_OK );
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

		result = av->Control( &target, &command, parameters, sizeof( parameters ), NULL, 0, NULL );

		return ( AV_Report( result ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( ! strcmp( argv[1], "capture" ) ) || ( ! strcmp( argv[1], "capture-mode" ) ) ||
		( ! strcmp( argv[1], "playback" ) ) )
	{
		return ( StreamFiles( av, &target, argc, argv ) ? RETURN_FAIL : RETURN_OK );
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

	if ( ( argc > 1 ) && ( ! strcmp( argv[1], "audio-pcm" ) ) )
	{
		return ( AV_Report( AV_AudioFile( argc, argv ) ) ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc > 1 ) && ( ! strcmp( argv[1], "video-frames" ) ) )
	{
		return ( AV_Report( AV_VideoFiles( argc, argv ) ) ? RETURN_FAIL : RETURN_OK );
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

	av = (PTR) GetInterface( base, USB2_AV_INTERFACE, USB2_AV_INTERFACE_VERSION, NULL );
	result = RETURN_FAIL;

	if ( ( av ) && ( av->Data.PositiveSize >= sizeof( *av ) ) )
	{
		result = Run( av, argc, argv );
	}
	else
	{
		fputs( "USB2AV requires an updated AV Control driver.\n", stderr );
	}

	if ( av )
	{
		DropInterface( (PTR) av );
	}

	CloseLibrary( base );

	return ( result );
}

// --
