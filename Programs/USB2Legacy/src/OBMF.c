
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

static U32
Read16( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) );
}

// --

static S32
Exchange( struct USB2_EPResource *in, struct USB2_EPResource *out, char **paths, U32 read_max, U32 write_max )
{
	FILE *file;

	U8 *data;
	U32 capacity;
	U32 length;
	S32 actual;
	S32 valid;

	// A longer read lets the controller consume a terminating ZLP at the limit.
	capacity = read_max + in->EndPointMax;

	if ( capacity < write_max + 1 )
	{
		capacity = write_max + 1;
	}

	data = malloc( capacity );

	if ( ! data )
	{
		return ( FALSE );
	}

	valid = FALSE;

	file = fopen( paths[0], "rb" );

	if ( ! file )
	{
		goto bailout;
	}

	length = fread( data, 1, write_max + 1, file );
	valid = ! ferror( file );

	fclose( file );

	if ( ( ! valid ) || ( ! length ) || ( length > write_max ) )
	{
		valid = FALSE;

		goto bailout;
	}

	valid = FALSE;
	out->IORequests[0]->io_AddZeroPackets = TRUE;

	if ( Legacy_BulkTransfer( out, data, length, FALSE ) != (S32) length )
	{
		goto bailout;
	}

	actual = Legacy_BulkTransfer( in, data, read_max + in->EndPointMax, TRUE );

	if ( ( actual <= 0 ) || ( (U32) actual > read_max ) )
	{
		goto bailout;
	}

	file = fopen( paths[1], "wb" );

	if ( ! file )
	{
		goto bailout;
	}

	length = fwrite( data, 1, actual, file );

	valid = ( fclose( file ) == 0 ) && ( length == (U32) actual );

bailout:

	free( data );

	return ( valid );
}

// --

S32
Legacy_OBMF( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	U8 desc[14];
	U32 read_max;
	U32 write_max;
	U32 number;
	S32 result;

	if ( ( ! Legacy_FunctionDescriptor( target, desc, sizeof( desc ) ) ) || ( desc[3] ) )
	{
		return ( FALSE );
	}

	write_max = Read16( desc + 4 );

	read_max = Read16( desc + 6 );

	if ( ( ! read_max ) || ( ! write_max ) )
	{
		return ( FALSE );
	}

	if ( ! argc )
	{
		printf( "OBMF version 0x%04X, maximum bulk IN %u, OUT %u, interrupt IN %u, OUT %u\n",
			(unsigned) Read16( desc + 12 ), (unsigned) read_max, (unsigned) write_max,
			(unsigned) Read16( desc + 10 ), (unsigned) Read16( desc + 8 ) );

		return ( TRUE );
	}

	if ( ( argc != 3 ) || ( strcmp( argv[0], "exchange" ) ) )
	{
		return ( FALSE );
	}

	number = target->Interface.IFC_Num;

	out = Legacy_BulkEndpoint( reg, number, target->Outputs[0] );

	if ( ! out )
	{
		return ( FALSE );
	}

	result = FALSE;

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( in )
	{
		result = Exchange( in, out, argv + 1, read_max, write_max );

		USB2_EPRes_Release( in );
	}

	USB2_EPRes_Release( out );

	return ( result );
}

// --
