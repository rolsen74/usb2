
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define DVB_TS_PACKET 188
#define DVB_TS_HEADER 10
#define DVB_TS_MAX ( LEGACY_LIMIT / DVB_TS_PACKET * DVB_TS_PACKET )

// --

static S32
ValidPackets( const U8 *data, U32 length )
{
	U32 idx;

	if ( ( ! length ) || ( length > DVB_TS_MAX ) || ( length % DVB_TS_PACKET ) )
	{
		return ( FALSE );
	}

	for ( idx = 0; idx < length; idx += DVB_TS_PACKET )
	{
		if ( data[idx] != 0x47 )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
Send( struct USB2_EPResource *resource, U8 *data, const char *path, U8 lts )
{
	FILE *file;

	U8 header[DVB_TS_HEADER];
	U32 length;
	S32 valid;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	length = fread( data, 1, DVB_TS_MAX + 1, file );
	valid = ! ferror( file );

	fclose( file );

	if ( ( ! valid ) || ( ! ValidPackets( data, length ) ) )
	{
		return ( FALSE );
	}

	memset( header, 0, sizeof( header ) );

	header[1] = lts;
	resource->IORequests[0]->io_AddZeroPackets = TRUE;

	return ( ( Legacy_BulkTransfer( resource, header, sizeof( header ), FALSE ) == sizeof( header ) ) &&
		( Legacy_BulkTransfer( resource, data, length, FALSE ) == (S32) length ) );
}

// --

static S32
Receive( struct USB2_EPResource *resource, U8 *data, const char *path, U8 lts )
{
	FILE *file;

	U8 header[DVB_TS_HEADER];
	S32 actual;
	U32 written;

	memset( header, 0, sizeof( header ) );

	header[1] = lts;

	actual = Legacy_BulkTransfer( resource, data, DVB_TS_HEADER + resource->EndPointMax, TRUE );

	if ( ( actual != sizeof( header ) ) || ( memcmp( data, header, sizeof( header ) ) ) )
	{
		return ( FALSE );
	}

	actual = Legacy_BulkTransfer( resource, data, DVB_TS_MAX + resource->EndPointMax, TRUE );

	if ( ( actual <= 0 ) || ( ! ValidPackets( data, actual ) ) )
	{
		return ( FALSE );
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, actual, file );

	return ( ( fclose( file ) == 0 ) && ( written == (U32) actual ) );
}

// --

S32
Legacy_DVBMedia( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;

	U8 *data;
	U8 endpoint;
	U32 lts;
	S32 read;
	S32 result;

	if ( ( argc != 3 ) || ( ! Legacy_Number( argv[1], 255, &lts ) ) )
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

	data = malloc( DVB_TS_MAX + resource->EndPointMax );

	if ( data )
	{
		result = read ? Receive( resource, data, argv[2], lts ) : Send( resource, data, argv[2], lts );

		free( data );
	}

	USB2_EPRes_Release( resource );

	return ( result );
}

// --
