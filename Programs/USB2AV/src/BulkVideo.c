
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Tool.h"

#include <proto/dos.h>
#include <proto/exec.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// --

#define AV_VIDEO_HEADER 32
#define AV_SOURCE_DATA 9
#define AV_SINK_DATA 10

// --

S32
AV_BulkSend( struct USB2AVIFace *av, const struct USB2_AVInfo *target, U16 entity, const char *path )
{
	struct USB2_AVCommand command;

	U8 *payload;
	U8 *frame;
	U32 size;
	U32 padded;
	S32 result;

	payload = AV_Load( path, &size, USB2_AV_MAX_PAYLOAD - AV_VIDEO_HEADER );

	if ( ! payload )
	{
		perror( path );

		return ( USB2_AV_IO_ERROR );
	}

	padded = ( size + 15U ) & ~15U;

	if ( padded > USB2_AV_MAX_PAYLOAD - AV_VIDEO_HEADER )
	{
		free( payload );

		return ( AV_Report( USB2_AV_BAD_ARGUMENT ) );
	}

	frame = calloc( 1, AV_VIDEO_HEADER + padded );

	if ( ! frame )
	{
		free( payload );

		return ( AV_Report( USB2_AV_NO_MEMORY ) );
	}

	memcpy( frame + AV_VIDEO_HEADER, payload, size );

	free( payload );

	command = (struct USB2_AVCommand) { .Entity = entity, .Selector = AV_SOURCE_DATA,
		.Type = USB2_AV_SET, .Property = USB2_AV_CURRENT };

	result = av->Control( target, &command, frame, AV_VIDEO_HEADER + padded, NULL, 0, NULL );

	free( frame );

	return ( AV_Report( result ) );
}

// --

S32
AV_Watch( struct USB2AVIFace *av, const struct USB2_AVInfo *target, U32 seconds, U16 entity, const char *path )
{
	struct USB2_AVEvent event;
	struct timespec start;
	struct timespec now;

	U8 *frame;
	U32 capacity;
	U32 actual;
	S32 result;

	frame = NULL;
	capacity = 0;

	if ( clock_gettime( CLOCK_MONOTONIC, &start ) )
	{
		return ( AV_Report( USB2_AV_IO_ERROR ) );
	}

	do
	{
		if ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C )
		{
			result = USB2_AV_CANCELLED;

			break;
		}

		result = av->GetEvent( target, &event, frame, capacity, &actual );

		if ( result == USB2_AV_SHORT_BUFFER )
		{
			free( frame );

			capacity = actual;

			frame = malloc( capacity );

			if ( ! frame )
			{
				result = USB2_AV_NO_MEMORY;
				break;
			}
		}
		else if ( result == USB2_AV_NO_EVENT )
		{
			if ( event.Dropped )
			{
				fprintf( stderr, "%u AV events lost.\n", (unsigned) event.Dropped );
			}

			Delay( 1 );
		}
		else if ( result )
		{
			break;
		}
		else
		{
			if ( event.Dropped )
			{
				fprintf( stderr, "%u AV events lost.\n", (unsigned) event.Dropped );
			}

			printf( "Entity %u selector 0x%04X pin %u input %u output %u, %u bytes%s\n",
				(unsigned) event.Address.Entity, (unsigned) event.Address.Selector,
				(unsigned) event.Address.InputPin, (unsigned) event.Address.InputChannel,
				(unsigned) event.Address.OutputChannel, (unsigned) actual, event.Vendor ? ", vendor" : "" );

			if ( ( event.Address.Entity == 1 ) && ( event.Address.Selector == 1 ) &&
				( actual == 8 ) && ( frame[4] & 1 ) )
			{
				puts( "AV description changed." );
			}

			if ( ( path ) && ( ! event.Vendor ) && ( event.Address.Entity == entity ) &&
				( event.Address.Selector == AV_SINK_DATA ) && ( event.Address.Property == USB2_AV_CURRENT ) &&
				( ! event.Address.InputPin ) && ( ! event.Address.InputChannel ) && ( ! event.Address.OutputChannel ) )
			{
				if ( ( actual < AV_VIDEO_HEADER ) || ( frame[0] & ~7 ) || ( frame[1] ) || ( actual & 15 ) )
				{
					result = USB2_AV_BAD_RESPONSE;
				}
				else if ( ! AV_Save( path, frame, actual ) )
				{
					perror( path );

					result = USB2_AV_IO_ERROR;
				}

				free( frame );

				return ( AV_Report( result ) );
			}
		}

		if ( clock_gettime( CLOCK_MONOTONIC, &now ) )
		{
			result = USB2_AV_IO_ERROR;

			break;
		}
	}
	while ( now.tv_sec - start.tv_sec < (time_t) seconds ||
		( now.tv_sec - start.tv_sec == (time_t) seconds && now.tv_nsec < start.tv_nsec ) );

	free( frame );

	if ( ( ! result ) || ( result == USB2_AV_NO_EVENT ) )
	{
		if ( path )
		{
			fputs( "No matching framebuffer notification arrived.\n", stderr );

			return ( USB2_AV_NO_EVENT );
		}

		return ( USB2_AV_OK );
	}

	return ( AV_Report( result ) );
}

// --
