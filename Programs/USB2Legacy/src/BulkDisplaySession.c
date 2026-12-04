
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "BulkDisplay.h"
#include <ctype.h>
#include <proto/dos.h>

// --

#define BDP_SCRIPT_LINE 1024
#define BDP_SCRIPT_ARGS 5

// --

static S32
SplitLine( char *line, char **args )
{
	char *end;

	S32 count;

	count = 0;

	while ( *line )
	{
		while ( isspace( (unsigned char) *line ) )
		{
			line++;
		}

		if ( ( ! *line ) || ( *line == '#' ) )
		{
			break;
		}

		if ( count == BDP_SCRIPT_ARGS - 1 )
		{
			return ( -1 );
		}

		if ( *line == '"' )
		{
			line++;

			end = strchr( line, '"' );

			if ( ( ! end ) || ( end == line ) || ( ( end[1] ) && ( ! isspace( (unsigned char) end[1] ) ) ) )
			{
				return ( -1 );
			}
		}
		else
		{
			end = line;

			while ( ( *end ) && ( ! isspace( (unsigned char) *end ) ) )
			{
				end++;
			}
		}

		args[count++] = line;

		if ( *end )
		{
			*end++ = 0;
		}

		line = end;
	}

	return ( count );
}

// --

static S32
WatchSession( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map,
	struct USB2_EPResource *endpoint, U32 count )
{
	struct BDPNotice notice;

	U64 deadline;
	U32 index;
	S32 status;

	for ( index = 0; index < count; index++ )
	{
		deadline = BDP_Now() + LEGACY_TIMEOUT;

		status = BDP_ReadNotice( endpoint, map, &notice, deadline, 0 );

		if ( status == BDP_IDLE )
		{
			fputs( "No Bulk Display notification arrived before the deadline.\n", stderr );

			return ( FALSE );
		}

		if ( status <= 0 )
		{
			return ( status );
		}

		status = BDP_DispatchNotice( reg, target->Interface.IFC_Num, map, &notice, deadline );

		if ( status <= 0 )
		{
			return ( status );
		}
	}

	return ( TRUE );
}

// --

static S32
RunLine( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map,
	struct USB2_EPResource *endpoint, int count, char **tokens )
{
	char *args[BDP_SCRIPT_ARGS];
	U32 sink;
	U32 notices;

	sink = 0;
	notices = 1;

	if ( ! strcmp( tokens[0], "watch" ) )
	{
		if ( ( count > 2 ) || ( ( count == 2 ) && ( ( ! Legacy_Number( tokens[1], 256, &notices ) ) || ( ! notices ) ) ) )
		{
			return ( FALSE );
		}

		return ( WatchSession( reg, target, map, endpoint, notices ) );
	}

	if ( ( ! strcmp( tokens[0], "command" ) ) || ( ! strcmp( tokens[0], "primary" ) ) )
	{
		if ( ( count != ( ! strcmp( tokens[0], "command" ) ? 3 : 4 ) ) ||
			( ! Legacy_Number( tokens[1], BDP_SINK_SLOTS - 1, &sink ) ) || ( ! map->Primary[sink] ) )
		{
			return ( FALSE );
		}
	}
	else if ( ( ( strcmp( tokens[0], "secondary" ) ) || ( count != 3 ) ) &&
		( ( strcmp( tokens[0], "time-sync" ) ) || ( count != 2 ) ) )
	{
		return ( FALSE );
	}

	args[0] = tokens[0];
	args[1] = NULL;

	memcpy( args + 2, tokens + 1, ( count - 1 ) * sizeof( args[0] ) );

	return ( BDP_Transfer( reg, target, map, endpoint, sink, count + 1, args ) );
}

// --

S32
BDP_Session( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map, const char *path )
{
	struct USB2_EPResource *endpoint;
	FILE *script;

	char line[BDP_SCRIPT_LINE];
	char *tokens[BDP_SCRIPT_ARGS - 1];
	U32 number;
	S32 count;
	S32 result;

	script = fopen( path, "r" );

	if ( ! script )
	{
		fprintf( stderr, "Could not open Bulk Display script %s.\n", path );

		return ( FALSE );
	}

	endpoint = Legacy_InterruptInput( reg, target );

	result = FALSE;
	number = 0;

	if ( ( ! endpoint ) || ( endpoint->EndPointMax != BDP_PACKET_SIZE ) )
	{
		fputs( "Could not open the Bulk Display notification endpoint.\n", stderr );
		goto bailout;
	}

	while ( fgets( line, sizeof( line ), script ) )
	{
		number++;

		if ( ( ! strchr( line, '\n' ) ) && ( ! feof( script ) ) )
		{
			result = FALSE;
			break;
		}

		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			result = FALSE;
			break;
		}

		count = SplitLine( line, tokens );

		if ( count < 0 )
		{
			result = FALSE;
			break;
		}

		if ( count )
		{
			result = RunLine( reg, target, map, endpoint, count, tokens );

			if ( result <= 0 )
			{
				break;
			}
		}
	}

	if ( ( ferror( script ) ) && ( result != BDP_DETACHED ) )
	{
		result = FALSE;
	}

	if ( result <= 0 )
	{
		fprintf( stderr, "Bulk Display session stopped at line %lu.\n", (unsigned long) number );
	}

bailout:

	if ( endpoint )
	{
		USB2_EPRes_Release( endpoint );
	}

	fclose( script );

	return ( result );
}

// --
