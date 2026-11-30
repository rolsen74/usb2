
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define OBMF_HEADER_SIZE 4
#define OBMF_RESPONSE 0x80
#define OBMF_DESCRIPTOR_SIZE 14

enum OBMFPipeIndex
{
	OBMF_BULK_OUT,
	OBMF_BULK_IN,
	OBMF_INTERRUPT_OUT,
	OBMF_INTERRUPT_IN,
	OBMF_PIPE_COUNT
};

struct OBMFPipe
{
	U32 Limit;
	U32 MaxPacket;
	U8 Address;
};

struct OBMFInterface
{
	struct OBMFPipe Pipes[OBMF_PIPE_COUNT];
	U32 Version;
};

// --

static U32
Read16( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) );
}

// --

static S32
ParseInterface( const U8 *config, U32 size, U32 number, struct OBMFInterface *interface )
{
	struct OBMFPipe *pipe;

	const U8 *desc;
	const U8 *functional;
	U32 offset;
	U32 length;
	U32 expected;
	U32 endpoints;
	U32 index;
	U8 type;
	S32 selected;

	functional = NULL;
	expected = 0;
	endpoints = 0;
	selected = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( selected )
			{
				break;
			}

			selected = ( length >= 9 ) && ( desc[2] == number ) && ( ! desc[3] ) &&
				( desc[5] == USBCLASS_Miscellaneous ) && ( desc[6] == 9 ) && ( desc[7] == 1 );

			if ( selected )
			{
				expected = desc[4];
			}
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) && ( length >= 3 ) && ( desc[2] == 1 ) )
		{
			if ( ( functional ) || ( length != OBMF_DESCRIPTOR_SIZE ) || ( desc[3] ) )
			{
				return ( FALSE );
			}

			functional = desc;
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( length < 7 ) || ( ! ( desc[2] & EPADR_EndPoint_Mask ) ) )
			{
				return ( FALSE );
			}

			type = desc[3] & EPATT_Type_Mask;

			if ( ( type != EPATT_Type_Bulk ) && ( type != EPATT_Type_Interrupt ) )
			{
				return ( FALSE );
			}

			index = type == EPATT_Type_Bulk ? OBMF_BULK_OUT : OBMF_INTERRUPT_OUT;
			index += ( desc[2] & EPADR_Dir_In ) != 0;
			pipe = &interface->Pipes[index];

			if ( pipe->Address )
			{
				return ( FALSE );
			}

			pipe->Address = desc[2];

			pipe->MaxPacket = Read16( desc + 4 ) & 0x7ff;

			endpoints++;
		}
	}

	if ( ( ! functional ) || ( endpoints != expected ) || ( size - offset == 1 ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < OBMF_PIPE_COUNT; index++ )
	{
		pipe = &interface->Pipes[index];

		pipe->Limit = Read16( functional + 4 + 2 * index );

		if ( ! pipe->Address )
		{
			if ( ( index < OBMF_INTERRUPT_OUT ) || ( pipe->Limit ) )
			{
				return ( FALSE );
			}

			continue;
		}

		if ( ( pipe->Limit < OBMF_HEADER_SIZE ) || ( ! pipe->MaxPacket ) ||
			( ( index >= OBMF_INTERRUPT_OUT ) && ( pipe->Limit > pipe->MaxPacket ) ) )
		{
			return ( FALSE );
		}
	}

	interface->Version = Read16( functional + 12 );

	return ( TRUE );
}

// --

static S32
ValidMessage( const U8 *data, U32 length, S32 interrupt )
{
	if ( ( length < OBMF_HEADER_SIZE ) || ( ( interrupt ) && ( ! data[0] ) ) ||
		( ( ! ( data[1] & OBMF_RESPONSE ) ) && ( data[1] ) ) )
	{
		return ( FALSE );
	}

	return ( Read16( data + 2 ) == length - OBMF_HEADER_SIZE );
}

// --

static struct USB2_EPResource *
OpenEndpoint( struct USB2_Register *reg, U32 number, U8 endpoint, U32 limit, S32 interrupt )
{
	struct USB2_EPResource *resource;

	if ( ! endpoint )
	{
		return ( NULL );
	}

	resource = interrupt ? USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EndPointNr, endpoint, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, TAG_END ) :
		Legacy_BulkEndpoint( reg, number, endpoint );

	if ( ( resource ) && ( ( ! resource->EndPointMax ) || ( ( interrupt ) && ( limit > resource->EndPointMax ) ) ) )
	{
		USB2_EPRes_Release( resource );

		return ( NULL );
	}

	return ( resource );
}

// --

static S32
Send( struct USB2_EPResource *resource, const char *path, U32 limit, S32 interrupt, S32 *channel )
{
	FILE *file;

	U8 *data;
	U32 length;
	S32 actual;
	S32 valid;

	data = malloc( limit + 1 );

	if ( ! data )
	{
		return ( FALSE );
	}

	valid = FALSE;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		goto bailout;
	}

	length = fread( data, 1, limit + 1, file );

	actual = ferror( file );

	fclose( file );

	if ( ( actual ) || ( length > limit ) || ( ! ValidMessage( data, length, interrupt ) ) )
	{
		goto bailout;
	}

	if ( channel )
	{
		if ( data[1] & OBMF_RESPONSE )
		{
			goto bailout;
		}

		*channel = data[0];
	}

	resource->IORequests[0]->io_AddZeroPackets = ! interrupt;

	actual = interrupt ? Legacy_InterruptTransfer( resource, data, length, FALSE ) :
		Legacy_BulkTransfer( resource, data, length, FALSE );

	valid = actual == (S32) length;

bailout:

	free( data );

	return ( valid );
}

// --

static S32
Receive( struct USB2_EPResource *resource, const char *path, U32 limit, S32 interrupt, S32 channel )
{
	FILE *file;

	U8 *data;
	U32 capacity;
	U32 length;
	S32 actual;
	S32 valid;

	// Leave room for the terminating bulk ZLP, even at the advertised limit.
	capacity = interrupt ? limit : limit + resource->EndPointMax;

	data = malloc( capacity );

	if ( ! data )
	{
		return ( FALSE );
	}

	valid = FALSE;

	actual = interrupt ? Legacy_InterruptRead( resource, data, capacity ) :
		Legacy_BulkTransfer( resource, data, capacity, TRUE );

	if ( ( actual < 0 ) || ( (U32) actual > limit ) || ( ! ValidMessage( data, actual, interrupt ) ) )
	{
		goto bailout;
	}

	if ( ( channel >= 0 ) && ( ( data[0] != channel ) || ( ! ( data[1] & OBMF_RESPONSE ) ) ) )
	{
		fputs( "OBMF-ICP: expected a response on the request channel.\n", stderr );

		goto bailout;
	}

	file = fopen( path, "wb" );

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
	struct OBMFInterface interface;
	const struct OBMFPipe *input;
	const struct OBMFPipe *output;

	U8 *config;
	U32 size;
	U32 number;
	S32 read;
	S32 exchange;
	S32 interrupt;
	S32 channel;
	S32 result;

	number = target->Interface.IFC_Num;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	memset( &interface, 0, sizeof( interface ) );

	result = ParseInterface( config, size, number, &interface );

	free( config );

	if ( ! result )
	{
		return ( FALSE );
	}

	if ( ! argc )
	{
		printf( "OBMF version 0x%04X, maximum bulk IN %u, OUT %u, interrupt IN %u, OUT %u\n",
			(unsigned) interface.Version, (unsigned) interface.Pipes[OBMF_BULK_IN].Limit,
			(unsigned) interface.Pipes[OBMF_BULK_OUT].Limit, (unsigned) interface.Pipes[OBMF_INTERRUPT_IN].Limit,
			(unsigned) interface.Pipes[OBMF_INTERRUPT_OUT].Limit );

		return ( TRUE );
	}

	exchange = ! strcmp( argv[0], "exchange" );

	interrupt = ( ! strcmp( argv[0], "interrupt-receive" ) ) || ( ! strcmp( argv[0], "interrupt-send" ) );

	read = ! strcmp( argv[0], interrupt ? "interrupt-receive" : "receive" );

	if ( ( argc != ( exchange ? 3 : 2 ) ) ||
		( ( ! exchange ) && ( ! interrupt ) && ( ! read ) && ( strcmp( argv[0], "send" ) ) ) )
	{
		return ( FALSE );
	}

	input = &interface.Pipes[interrupt ? OBMF_INTERRUPT_IN : OBMF_BULK_IN];
	output = &interface.Pipes[interrupt ? OBMF_INTERRUPT_OUT : OBMF_BULK_OUT];
	channel = -1;
	in = NULL;
	out = NULL;
	result = FALSE;

	if ( ( read ) || ( exchange ) )
	{
		in = OpenEndpoint( reg, number, input->Address, input->Limit, interrupt );

		if ( ! in )
		{
			goto bailout;
		}
	}

	if ( ! read )
	{
		out = OpenEndpoint( reg, number, output->Address, output->Limit, interrupt );

		if ( ( ! out ) || ( ! Send( out, argv[1], output->Limit, interrupt, exchange ? &channel : NULL ) ) )
		{
			goto bailout;
		}
	}

	result = TRUE;

	if ( in )
	{
		result = Receive( in, argv[exchange ? 2 : 1], input->Limit, interrupt, channel );
	}

bailout:

	if ( out )
	{
		USB2_EPRes_Release( out );
	}

	if ( in )
	{
		USB2_EPRes_Release( in );
	}

	return ( result );
}

// --
