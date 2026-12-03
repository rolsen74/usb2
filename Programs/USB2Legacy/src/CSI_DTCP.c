
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "ContentSecurity.h"

#include <proto/dos.h>
#include <unistd.h>

// --

struct DTCPRequest
{
	const char *Name;
	U8 Code;
	S32 Read;
};

static const struct DTCPRequest Requests[] =
{
	{ "get-command",  0x80, TRUE  },
	{ "put-command",  0x81, FALSE },
	{ "get-response", 0x82, TRUE  },
	{ "put-response", 0x83, FALSE },
	{ "get-data",     0x84, TRUE  },
	{ "put-data",     0x85, FALSE }
};

// --

static FILE *
OpenOutput( const char *path, char **staging )
{
	FILE *file;

	BPTR lock;
	char *name;
	size_t length;
	S32 descriptor;

	lock = Lock( path, ACCESS_READ );

	if ( lock )
	{
		UnLock( lock );

		fprintf( stderr, "DTCP output already exists at %s.\n", path );

		return ( NULL );
	}

	if ( IoErr() != ERROR_OBJECT_NOT_FOUND )
	{
		return ( NULL );
	}

	length = strlen( path ) + sizeof( ".XXXXXX" );

	name = malloc( length );

	if ( ! name )
	{
		return ( NULL );
	}

	snprintf( name, length, "%s.XXXXXX", path );

	descriptor = mkstemp( name );

	if ( descriptor < 0 )
	{
		free( name );

		return ( NULL );
	}

	file = fdopen( descriptor, "wb" );

	if ( ! file )
	{
		close( descriptor );

		remove( name );

		free( name );

		return ( NULL );
	}

	*staging = name;

	return ( file );
}

// --

S32
CSI_DTCP( struct USB2_Register *reg, U32 number, const struct CSIConfig *csi, int argc, char **argv )
{
	const struct DTCPRequest *request;

	FILE *file;
	char *staging;
	U8 *data;
	U8 active;
	U8 type;
	U32 channel;
	U32 length;
	U32 index;
	S32 actual;
	S32 result;

	if ( ( argc < 3 ) || ( ! Legacy_Number( argv[0], 255, &channel ) ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < sizeof( Requests ) / sizeof( Requests[0] ); index++ )
	{
		if ( ! strcmp( argv[1], Requests[index].Name ) )
		{
			break;
		}
	}

	if ( index == sizeof( Requests ) / sizeof( Requests[0] ) )
	{
		return ( FALSE );
	}

	request = &Requests[index];
	length = LEGACY_LIMIT;
	type = REQTYPE_Class | REQTYPE_Interface;

	if ( request->Read )
	{
		if ( ( argc != 4 ) || ( ! Legacy_Number( argv[3], LEGACY_LIMIT, &length ) ) || ( ! length ) )
		{
			return ( FALSE );
		}

		type |= REQTYPE_Read;
	}
	else if ( argc != 3 )
	{
		return ( FALSE );
	}

	if ( ( ! CSI_GetMethod( reg, number, csi, channel, &active ) ) || ( active != 2 ) )
	{
		fputs( "Select DTCP (method 2) on this channel first.\n", stderr );

		return ( FALSE );
	}

	if ( ( csi->Methods[2][0] != 6 ) || ( csi->Methods[2][4] ) || ( csi->Methods[2][5] != 1 ) )
	{
		fputs( "Unsupported DTCP method descriptor version or length.\n", stderr );

		return ( FALSE );
	}

	data = malloc( length );

	if ( ! data )
	{
		return ( FALSE );
	}

	result = FALSE;
	staging = NULL;

	if ( request->Read )
	{
		file = OpenOutput( argv[2], &staging );

		if ( ! file )
		{
			goto bailout;
		}
	}
	else
	{
		file = fopen( argv[2], "rb" );

		if ( ! file )
		{
			goto bailout;
		}

		length = fread( data, 1, length, file );

		result = ( length ) && ( fgetc( file ) == EOF ) && ( ! ferror( file ) );

		result = ( fclose( file ) == 0 ) && ( result );

		if ( ! result )
		{
			goto bailout;
		}
	}

	actual = Legacy_Control( reg, type, request->Code, 2, ( channel << 8 ) | number, data, length );

	if ( request->Read )
	{
		result = ( actual >= 0 ) && ( fwrite( data, 1, actual, file ) == (U32) actual );

		result = ( fclose( file ) == 0 ) && ( result );

		if ( result )
		{
			// AmigaDOS Rename refuses to replace a file created by another caller.
			result = Rename( staging, argv[2] ) != 0;
		}

		if ( ! result )
		{
			remove( staging );
		}

		free( staging );
	}
	else
	{
		result = actual >= 0;
	}

bailout:

	free( data );

	return ( result );
}

// --
