
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define VISION_EVENT_MAX 4096
#define VISION_EVENT_HEADER 12
#define VISION_EVENT_MIN 24

// --

static S32
Receive( struct USB2_EPResource *in, const char *path )
{
	FILE *file;

	U8 *packet;
	U32 capacity;
	U32 written;
	S32 actual;
	S32 result;

	capacity = VISION_EVENT_MAX + in->EndPointMax;

	packet = malloc( capacity );

	if ( ! packet )
	{
		return ( FALSE );
	}

	result = FALSE;

	actual = Legacy_BulkTransfer( in, packet, capacity, TRUE );

	if ( ( actual < VISION_EVENT_MIN ) || ( actual > VISION_EVENT_MAX ) ||
		( memcmp( packet, "U3VE", 4 ) ) || ( Legacy_VisionLE( packet + 4, 2 ) ) ||
		( Legacy_VisionLE( packet + 6, 2 ) != 0x0c00 ) ||
		( Legacy_VisionLE( packet + 8, 2 ) != (U32) actual - VISION_EVENT_HEADER ) || ( Legacy_VisionLE( packet + 12, 2 ) ) )
	{
		goto bailout;
	}

	printf( "Event 0x%04X, request %u, timestamp 0x%04X%04X%04X%04X ns, %u data bytes\n",
		(unsigned) Legacy_VisionLE( packet + 14, 2 ), (unsigned) Legacy_VisionLE( packet + 10, 2 ),
		(unsigned) Legacy_VisionLE( packet + 22, 2 ), (unsigned) Legacy_VisionLE( packet + 20, 2 ),
		(unsigned) Legacy_VisionLE( packet + 18, 2 ), (unsigned) Legacy_VisionLE( packet + 16, 2 ),
		(unsigned) ( actual - VISION_EVENT_MIN ) );

	if ( ! path )
	{
		result = TRUE;

		goto bailout;
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		goto bailout;
	}

	written = fwrite( packet, 1, actual, file );

	result = ( fclose( file ) == 0 ) && ( written == (U32) actual );

bailout:

	free( packet );

	return ( result );
}

// --

S32
Legacy_VisionEvent( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *in;

	S32 result;

	if ( argc > 1 )
	{
		return ( FALSE );
	}

	in = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	result = Receive( in, argc ? argv[0] : NULL );

	USB2_EPRes_Release( in );

	return ( result );
}

// --
