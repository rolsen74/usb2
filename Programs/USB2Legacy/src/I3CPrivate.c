
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "I3C.h"

#include <devices/usb2env.h>
#include <proto/dos.h>
#include <strings.h>
#include <time.h>

// --

#define I3C_TRANSFER_HEADER 4U
#define I3C_COMMAND_BLOCK 20U
#define I3C_RESPONSE_HEADER 4U
#define I3C_RESPONSE_DESCRIPTOR 8U
#define I3C_LENGTH_MASK 0x003fffffU
#define I3C_RESPONSE_DATA ( 1U << 24 )
#define I3C_RESPONSE_ATTEMPTED ( 1U << 25 )
#define I3C_REQUEST_DATA ( 1U << 16 )
#define I3C_COMMAND_READ 8U
#define I3C_PENDING 6U
#define I3C_SKIPPED 16U
#define I3C_UNCONFIRMED 17U
#define I3C_MAX_COMMANDS 16U
#define I3C_REPLY_TIMEOUT 5000000U
#define I3C_RECEIVE_MIN 65536U

struct I3COperation
{
	const char *Path;
	U8 *Data;
	U32 Length;
	U32 Actual;
	U16 Command;
	U8 Address;
	U8 Type;
	S32 Variable;
	S32 Indeterminate;
	S32 Overflow;
	U8 Status;
	S32 Read;
};

struct I3CTransfer
{
	struct I3COperation Operations[I3C_MAX_COMMANDS];
	struct I3CEvents Events;
	U32 Rate;
	U8 Mode;
	U8 ErrorPolicy;
	S32 RateSpecified;
	U32 Count;
	U32 Completed;
	U32 FirstID;
	U32 RequestSize;
	U32 ResponseSize;
	U32 WireMax;
};

// --

U32
Legacy_I3CDWord( const U8 *data )
{
	return ( data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

S32
Legacy_I3CBufferAvailable( struct USB2_Register *reg, U16 number, U32 *size )
{
	U8 data[4];

	if ( Legacy_Control( reg, I3C_CLASS_IN, I3C_GET_BUFFER_AVAILABLE, 0, number, data, sizeof( data ) ) != sizeof( data ) )
	{
		return ( FALSE );
	}

	*size = Legacy_I3CDWord( data );

	return ( TRUE );
}

// --

void
Legacy_I3CPutDWord( U8 *data, U32 value )
{
	data[0] = value;
	data[1] = value >> 8;
	data[2] = value >> 16;
	data[3] = value >> 24;
}

// --

static U32
Aligned( U32 length )
{
	return ( ( length + 3 ) & ~3U );
}

// --

U64
Legacy_I3CNow( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 + 1 );
}

// --

S32
Legacy_I3CTargetAddress( U32 address )
{
	U32 distance;

	// Exclude the broadcast address and addresses one bit away from it.
	distance = address ^ 0x7e;

	return ( ( address >= 8 ) && ( address < 128 ) && ( distance & ( distance - 1 ) ) );
}

// --

static S32
Controller( struct USB2_Register *reg, U16 number, struct I3CTransfer *transfer )
{
	struct I3CCapabilities capabilities;

	U8 *table;
	U32 length;
	U32 flags;
	U32 offset;
	U32 matches;
	U32 rates;
	U32 index;
	U32 address;
	U32 type;
	S32 valid;

	if ( ( ! Legacy_I3CReadCapabilities( reg, number, &capabilities ) ) || ( ! capabilities.Usable ) )
	{
		return ( FALSE );
	}

	rates = 0;

	if ( ( capabilities.Basic ) && ( ! transfer->Mode ) )
	{
		rates = 1;
	}
	else if ( capabilities.Role == I3C_CONTROLLER )
	{
		if ( transfer->Mode == 8 )
		{
			rates = capabilities.I2CRates & 7;

			for ( index = 0; index < 3; index++ )
			{
				if ( capabilities.I2CCustomRate[index] )
				{
					rates |= capabilities.I2CRates & ( 8U << index );
				}
			}
		}
		else if ( capabilities.Modes & ( 1U << transfer->Mode ) )
		{
			rates = capabilities.Rates & 0x1f;

			for ( index = 0; index < 2; index++ )
			{
				if ( capabilities.CustomRate[index] )
				{
					rates |= capabilities.Rates & ( 0x20U << index );
				}
			}
		}
	}

	if ( ( ! rates ) || ( ( transfer->RateSpecified ) && ( ! ( rates & ( 1U << transfer->Rate ) ) ) ) )
	{
		fputs( "The I3C controller does not advertise the requested transfer mode and rate.\n", stderr );

		return ( FALSE );
	}

	while ( ! ( rates & ( 1U << transfer->Rate ) ) )
	{
		transfer->Rate++;
	}

	table = Legacy_I3CReadTable( reg, number, I3C_GET_TARGETS, &length );

	if ( ! table )
	{
		fputs( "I3C target table unavailable. Check that the bus is initialized.\n", stderr );

		return ( FALSE );
	}

	valid = ( ! table[2] ) && ( ! table[3] ) && ( ! ( ( length - 4 ) % I3C_TARGET_ENTRY_SIZE ) );
	type = ( transfer->Mode == 8 ) ? 1 : 0;

	for ( index = 0; ( valid ) && ( index < transfer->Count ); index++ )
	{
		address = transfer->Operations[index].Address;

		if ( ( address == 0x7e ) || ( transfer->Operations[index].Type == 3 ) )
		{
			continue;
		}

		matches = 0;

		for ( offset = 4; offset < length; offset += I3C_TARGET_ENTRY_SIZE )
		{
			flags = Legacy_I3CDWord( table + offset );

			if ( ( flags & 0xff ) == address )
			{
				if ( ( ( flags >> 20 ) & 15 ) != type )
				{
					matches = 0;

					break;
				}

				matches++;
			}
		}

		valid = matches == 1;

		if ( ! valid )
		{
			fprintf( stderr, "Address 0x%02X does not identify a unique target of the requested type.\n", (unsigned) address );
		}
	}

	free( table );

	return ( valid );
}

// --

static S32
LoadOperation( struct I3COperation *operation, const char *path, U32 limit )
{
	FILE *file;

	long size;
	S32 result;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	result = FALSE;

	if ( ! fseek( file, 0, SEEK_END ) )
	{
		size = ftell( file );

		if ( ( size > 0 ) && ( (unsigned long) size <= limit ) && ( ! fseek( file, 0, SEEK_SET ) ) )
		{
			operation->Data = malloc( size );

			if ( operation->Data )
			{
				operation->Length = size;

				result = fread( operation->Data, 1, size, file ) == (U32) size;
			}
		}
	}

	fclose( file );

	return ( result );
}

// --

static S32
BusMode( const char *name, U8 *mode )
{
	static const char *const modes[] = { "sdr", "hdr-ddr", "hdr-ts", "hdr-bt" };

	U32 index;

	for ( index = 0; index < sizeof( modes ) / sizeof( *modes ); index++ )
	{
		if ( ! strcmp( name, modes[index] ) )
		{
			*mode = index;

			return ( TRUE );
		}
	}

	*mode = 8;

	return ( ! strcmp( name, "i2c" ) );
}

// --

static S32
ParseOperations( struct I3CTransfer *transfer, int argc, char **argv )
{
	struct I3COperation *operation;

	const char *verb;
	U32 available;
	U32 index;
	U32 address;
	U32 value;
	U32 defining;
	S32 bus;
	S32 list;
	S32 ccc;
	S32 reset_ccc;
	S32 reset_started;

	if ( argc < 3 )
	{
		return ( FALSE );
	}

	bus = ! strcmp( argv[0], "bus" );
	list = bus || ! strcmp( argv[0], "transfer" );
	reset_ccc = TRUE;
	reset_started = FALSE;
	address = 0;
	available = LEGACY_LIMIT;
	verb = list ? NULL : argv[0];

	if ( bus )
	{
		if ( ( argc < 4 ) || ( ! BusMode( argv[1], &transfer->Mode ) ) )
		{
			return ( FALSE );
		}

		if ( strcmp( argv[2], "auto" ) )
		{
			if ( ! Legacy_Number( argv[2], 6, &transfer->Rate ) )
			{
				return ( FALSE );
			}

			transfer->RateSpecified = TRUE;
		}

		argv += 3;
		argc -= 3;

		if ( ( argc > 2 ) && ( ! strcmp( argv[0], "error-policy" ) ) )
		{
			if ( ! Legacy_Number( argv[1], 4, &value ) )
			{
				return ( FALSE );
			}

			transfer->ErrorPolicy = value;
			argv += 2;
			argc -= 2;
		}
	}
	else
	{
		if ( ( ! Legacy_Number( argv[1], 127, &address ) ) || ( ! Legacy_I3CTargetAddress( address ) ) )
		{
			return ( FALSE );
		}

		argv += 2;
		argc -= 2;
	}

	while ( transfer->Count < I3C_MAX_COMMANDS )
	{
		if ( list )
		{
			if ( ! argc )
			{
				return ( FALSE );
			}

			verb = *argv++;
			argc--;
		}

		operation = &transfer->Operations[transfer->Count++];
		operation->Status = I3C_UNCONFIRMED;

		if ( ( bus ) && ( ! strcmp( verb, "reset-pattern" ) ) )
		{
			if ( ( transfer->Mode ) || ( transfer->ErrorPolicy ) || ( ! reset_ccc ) )
			{
				return ( FALSE );
			}

			operation->Type = 3;
			transfer->RequestSize += I3C_COMMAND_BLOCK;
			transfer->ResponseSize += I3C_RESPONSE_HEADER + I3C_RESPONSE_DESCRIPTOR;
			transfer->WireMax += I3C_RESPONSE_HEADER + I3C_RESPONSE_DESCRIPTOR;

			reset_started = TRUE;

			if ( ! argc )
			{
				return ( TRUE );
			}

			continue;
		}

		if ( reset_started )
		{
			return ( FALSE );
		}

		ccc = bus && ( ! strncmp( verb, "ccc-", 4 ) );

		if ( bus )
		{
			if ( ( argc < 2 ) || ( ! Legacy_Number( argv[0], 127, &address ) ) )
			{
				return ( FALSE );
			}

			argv++;
			argc--;

			if ( ( transfer->Mode == 8 ) ? ( address < 8 || address > 0x77 ) :
				( ! Legacy_I3CTargetAddress( address ) && ( ! ccc || address != 0x7e ) ) )
			{
				return ( FALSE );
			}
		}

		operation->Address = address;

		if ( ccc )
		{
			if ( ( transfer->Mode ) || ( argc < 3 ) || ( ! Legacy_Number( argv[0], 255, &value ) ) ||
				( ( ( value & 0x80 ) == 0 ) != ( address == 0x7e ) ) )
			{
				return ( FALSE );
			}

			operation->Type = 1;
			operation->Command = value << 8;

			if ( strcmp( argv[1], "-" ) )
			{
				if ( ! Legacy_Number( argv[1], 255, &defining ) )
				{
					return ( FALSE );
				}

				operation->Type = 2;
				operation->Command |= defining;
			}

			verb += 4;
			argv += 2;
			argc -= 2;
		}
		else if ( transfer->Mode && transfer->Mode != 8 )
		{
			if ( ( argc < 2 ) || ( ! Legacy_Number( argv[0], 65535, &value ) ) )
			{
				return ( FALSE );
			}

			operation->Command = value;
			argv++;
			argc--;
		}

		if ( ( ! strcmp( verb, "read" ) ) || ( bus && ( ! strcmp( verb, "read-up-to" ) || ! strcmp( verb, "read-variable" ) ) ) )
		{
			if ( ( argc < 2 ) || ( address == 0x7e ) ||
				( ! Legacy_Number( argv[0], available, &operation->Length ) ) || ( ! operation->Length ) )
			{
				return ( FALSE );
			}

			operation->Read = TRUE;
			operation->Variable = strcmp( verb, "read" ) != 0;
			operation->Indeterminate = ! strcmp( verb, "read-variable" );
			operation->Path = argv[1];

			for ( index = 0; index + 1 < transfer->Count; index++ )
			{
				if ( ( transfer->Operations[index].Read ) && ( ! strcasecmp( transfer->Operations[index].Path, operation->Path ) ) )
				{
					return ( FALSE );
				}
			}

			operation->Data = malloc( operation->Length );

			if ( ! operation->Data )
			{
				return ( FALSE );
			}

			argv += 2;
			argc -= 2;
		}
		else if ( ( ! strcmp( verb, "write" ) ) && ( argc ) )
		{
			if ( ( ! ccc || strcmp( argv[0], "-" ) ) && ( ! LoadOperation( operation, argv[0], available ) ) )
			{
				return ( FALSE );
			}

			argv++;
			argc--;
		}
		else
		{
			return ( FALSE );
		}

		if ( transfer->ErrorPolicy == 3 && ! operation->Read )
		{
			return ( FALSE );
		}

		// Target reset lists may only contain RSTACT commands before the pattern.
		reset_ccc = reset_ccc && operation->Type == 2 && ! operation->Read && ! operation->Length &&
			( ( operation->Command >> 8 ) == 0x2a || ( operation->Command >> 8 ) == 0x9a );

		available -= operation->Length;
		transfer->RequestSize += I3C_COMMAND_BLOCK;
		transfer->ResponseSize += I3C_RESPONSE_HEADER + I3C_RESPONSE_DESCRIPTOR;
		transfer->WireMax += I3C_RESPONSE_HEADER + I3C_RESPONSE_DESCRIPTOR;

		if ( operation->Read )
		{
			transfer->ResponseSize += Aligned( operation->Length );
			transfer->WireMax += operation->Length * ( I3C_RESPONSE_HEADER + I3C_RESPONSE_DESCRIPTOR + 4 );
		}
		else
		{
			transfer->RequestSize += Aligned( operation->Length );
		}

		if ( ! argc )
		{
			return ( TRUE );
		}

		if ( ! list )
		{
			return ( FALSE );
		}
	}

	return ( FALSE );
}

// --

static void
Encode( const struct I3CTransfer *transfer, U8 *data )
{
	const struct I3COperation *operation;

	U32 index;
	U32 flags;

	data += I3C_TRANSFER_HEADER;

	for ( index = 0; index < transfer->Count; index++ )
	{
		operation = &transfer->Operations[index];
		flags = operation->Type;

		if ( operation->Type != 3 )
		{
			flags |= ( (U32) operation->Address << 8 ) | ( (U32) transfer->Mode << 16 ) | ( transfer->Rate << 21 ) |
				( (U32) transfer->ErrorPolicy << 4 ) | ( operation->Read ? I3C_COMMAND_READ : 0 );
		}

		Legacy_I3CPutDWord( data, ( transfer->FirstID + index ) |
			( ( ! operation->Read && operation->Length ) ? I3C_REQUEST_DATA : 0 ) );

		Legacy_I3CPutDWord( data + 4, flags );

		Legacy_I3CPutDWord( data + 8, operation->Command );

		Legacy_I3CPutDWord( data + 12, operation->Indeterminate ? I3C_LENGTH_MASK : operation->Length );

		data += I3C_COMMAND_BLOCK;

		if ( ( ! operation->Read ) && ( operation->Length ) )
		{
			memcpy( data, operation->Data, operation->Length );

			data += Aligned( operation->Length );
		}
	}
}

// --

static S32
Decode( struct I3CTransfer *transfer, const U8 *data, U32 size )
{
	struct I3COperation *operation;

	U32 offset;
	U32 header;
	U32 descriptor;
	U32 id;
	U32 length;
	U32 padded;
	U32 code;
	U32 n;

	if ( ( size < I3C_TRANSFER_HEADER ) || ( size & 3 ) )
	{
		return ( FALSE );
	}

	header = Legacy_I3CDWord( data );

	if ( ( header & 3 ) == 1 || ( header & 3 ) == 3 )
	{
		return ( Legacy_I3CBulkEvent( &transfer->Events, data, size ) );
	}

	if ( ( header & 3 ) == 2 )
	{
		fprintf( stderr, "I3C vendor response for request %04X (%u bytes).\n",
			(unsigned) ( header >> 16 ), (unsigned) size );

		return ( TRUE );
	}

	if ( ( header ) || ( size < I3C_TRANSFER_HEADER + I3C_RESPONSE_HEADER ) )
	{
		return ( FALSE );
	}

	id = Legacy_I3CDWord( data + I3C_TRANSFER_HEADER ) & 0xffff;

	if ( ( id < transfer->FirstID ) || ( id >= transfer->FirstID + transfer->Count ) )
	{
		return ( TRUE );
	}

	offset = I3C_TRANSFER_HEADER;

	while ( offset < size )
	{
		if ( size - offset < I3C_RESPONSE_HEADER )
		{
			return ( FALSE );
		}

		header = Legacy_I3CDWord( data + offset );

		id = header & 0xffff;
		offset += I3C_RESPONSE_HEADER;

		if ( ( id < transfer->FirstID ) || ( id >= transfer->FirstID + transfer->Count ) || ( header & 0xfcff0000U ) )
		{
			return ( FALSE );
		}

		operation = &transfer->Operations[id - transfer->FirstID];

		if ( operation->Status != I3C_UNCONFIRMED )
		{
			return ( FALSE );
		}

		if ( ! ( header & I3C_RESPONSE_ATTEMPTED ) )
		{
			if ( ( operation->Actual ) || ( header & I3C_RESPONSE_DATA ) )
			{
				return ( FALSE );
			}

			operation->Status = I3C_SKIPPED;
			transfer->Completed++;

			continue;
		}

		if ( size - offset < I3C_RESPONSE_DESCRIPTOR )
		{
			return ( FALSE );
		}

		descriptor = Legacy_I3CDWord( data + offset );

		if ( ( descriptor & 0x0fc00000U ) || ( Legacy_I3CDWord( data + offset + 4 ) ) )
		{
			return ( FALSE );
		}

		offset += I3C_RESPONSE_DESCRIPTOR;
		length = descriptor & I3C_LENGTH_MASK;
		code = descriptor >> 28;
		padded = Aligned( length );

		if ( ( padded > size - offset ) || ( ( length != 0 ) != ( ( header & I3C_RESPONSE_DATA ) != 0 ) ) ||
			( ( length ) && ( ! operation->Read ) ) ||
			( ( code == I3C_PENDING ) && ( ! operation->Read ) ) )
		{
			return ( FALSE );
		}

		for ( n = length; n < padded; n++ )
		{
			if ( data[offset + n] )
			{
				return ( FALSE );
			}
		}

		if ( length > operation->Length - operation->Actual )
		{
			operation->Overflow = TRUE;
			length = operation->Length - operation->Actual;
		}

		if ( length )
		{
			memcpy( operation->Data + operation->Actual, data + offset, length );

			operation->Actual += length;
		}

		offset += padded;

		if ( code != I3C_PENDING )
		{
			operation->Status = code;
			transfer->Completed++;
		}
	}

	return ( TRUE );
}

// --

static S32
CheckOrder( const struct I3CTransfer *transfer )
{
	U32 index;
	U8 status;
	S32 failed;

	failed = FALSE;

	for ( index = 0; index < transfer->Count; index++ )
	{
		status = transfer->Operations[index].Status;

		if ( failed != ( status == I3C_SKIPPED ) )
		{
			return ( FALSE );
		}

		if ( status == I3C_SKIPPED )
		{
			continue;
		}

		switch ( transfer->ErrorPolicy )
		{
			case 1:
				failed = status && status != 5;
				break;
			case 2:
				failed = FALSE;
				break;
			case 3:
				failed = ( status == 7 ) || ( ! status && ! transfer->Operations[index].Variable &&
					( transfer->Operations[index].Actual != transfer->Operations[index].Length ) );
				break;
			default:
				failed = status != 0;
				break;
		}
	}

	return ( TRUE );
}

// --

static S32
Exchange( struct I3CTransfer *transfer, struct USB2_EPResource *in, struct USB2_EPResource *out, USB2_ID interface )
{
	U8 *request;
	U8 *response;
	U64 now;
	U64 deadline;
	U32 capacity;
	U32 index;
	U16 completed;
	U16 saved;
	S32 actual;
	S32 valid;
	S32 result;

	if ( Legacy_I3CBlocked( interface ) )
	{
		return ( FALSE );
	}

	capacity = Legacy_I3CFrameCapacity( in, transfer->WireMax > I3C_RECEIVE_MIN ? transfer->WireMax : I3C_RECEIVE_MIN );

	for ( index = 0; index < transfer->Count; index++ )
	{
		if ( transfer->Operations[index].Indeterminate )
		{
			capacity = Legacy_I3CFrameCapacity( in, I3C_LENGTH_MASK + 16 );

			break;
		}
	}

	if ( ! capacity )
	{
		return ( FALSE );
	}

	result = FALSE;
	saved = 0;
	transfer->Events.Interface = interface;

	request = calloc( 1, transfer->RequestSize );

	response = malloc( capacity );

	if ( ( ! request ) || ( ! response ) )
	{
		goto bailout;
	}

	now = Legacy_I3CNow();

	if ( ! now )
	{
		goto bailout;
	}

	transfer->FirstID = now % ( 65536U - I3C_MAX_COMMANDS );

	Encode( transfer, request );

	out->IORequests[0]->io_AddZeroPackets = TRUE;

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		goto bailout;
	}

	// Hold this interface's ID range across invocations if the exchange fails.
	if ( ! Legacy_I3CRecord( interface, transfer->FirstID, transfer->Count ) )
	{
		fputs( "Could not record the outstanding I3C request in ENV:USB2.\n", stderr );

		goto bailout;
	}

	if ( Legacy_BulkTransfer( out, request, transfer->RequestSize, FALSE ) != (S32) transfer->RequestSize )
	{
		goto bailout;
	}

	now = Legacy_I3CNow();

	if ( ! now )
	{
		goto bailout;
	}

	deadline = now + I3C_REPLY_TIMEOUT;

	while ( ( transfer->Completed < transfer->Count ) || ( transfer->Events.Sequence ) )
	{
		actual = Legacy_I3CReadFrame( in, response, capacity, deadline );
		valid = ( actual >= 0 ) && ( ( ! actual ) || ( Decode( transfer, response, actual ) ) );
		completed = 0;

		for ( index = 0; index < transfer->Count; index++ )
		{
			if ( transfer->Operations[index].Status != I3C_UNCONFIRMED )
			{
				completed |= 1U << index;
			}
		}

		if ( saved != completed )
		{
			if ( ! Legacy_I3CRecordProgress( interface, transfer->FirstID, transfer->Count, completed ) )
			{
				goto bailout;
			}

			saved = completed;
		}

		if ( ! valid )
		{
			if ( actual == -2 )
			{
				fputs( "I3C response exceeded the available frame buffer. Use drain or reset.\n", stderr );
			}
			else if ( transfer->ErrorPolicy == 4 && actual < 0 )
			{
				fputs( "Use notify to check for a stalled I3C Request ID before cancel or resume.\n", stderr );
			}

			goto bailout;
		}
	}

	if ( ! Legacy_I3CForget( interface ) )
	{
		fputs( "Could not clear the I3C request record in ENV:USB2. Use drain.\n", stderr );

		goto bailout;
	}

	if ( ! CheckOrder( transfer ) )
	{
		fputs( "I3C command results disagree with the requested error policy.\n", stderr );

		goto bailout;
	}

	result = TRUE;

bailout:
	free( response );

	free( request );

	return ( result );
}

// --

static S32
Run( struct USB2_Register *reg, const struct LegacyTarget *target, struct I3CTransfer *transfer )
{
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	U32 available;
	U16 number;
	S32 result;

	number = target->Interface.IFC_Num;

	if ( ( transfer->Mode == 8 && target->I3CVersion && ! ( target->I3CAttributes & I3C_DESC_I2C ) ) ||
		( ! Controller( reg, number, transfer ) ) )
	{
		return ( FALSE );
	}

	if ( ( ! Legacy_I3CBufferAvailable( reg, number, &available ) ) ||
		( available < transfer->RequestSize + transfer->ResponseSize ) )
	{
		fputs( "I3C controller buffer is unavailable or too small for this transfer.\n", stderr );

		return ( FALSE );
	}

	out = Legacy_BulkEndpoint( reg, number, target->Outputs[0] );

	if ( ! out )
	{
		return ( FALSE );
	}

	result = FALSE;

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( in )
	{
		result = Exchange( transfer, in, out, target->Interface.IFC_ID );

		USB2_EPRes_Release( in );
	}

	USB2_EPRes_Release( out );

	return ( result );
}

// --

static S32
Report( const struct I3CTransfer *transfer, S32 complete )
{
	const struct I3COperation *operation;

	U32 index;
	S32 result;

	result = complete;

	for ( index = 0; index < transfer->Count; index++ )
	{
		operation = &transfer->Operations[index];

		if ( operation->Status == I3C_SKIPPED )
		{
			fprintf( stderr, "I3C command %u skipped after a previous bus error.\n", (unsigned) index + 1 );
		}
		else if ( operation->Status == I3C_UNCONFIRMED )
		{
			fprintf( stderr, "I3C command %u has no confirmed result.\n", (unsigned) index + 1 );
		}
		else if ( operation->Status )
		{
			fprintf( stderr, "I3C command %u failed with status 0x%X%s.\n", (unsigned) index + 1,
				(unsigned) operation->Status, operation->Status == 5 ? " (target NACK)" : "" );
		}
		else if ( operation->Overflow )
		{
			fprintf( stderr, "I3C command %u exceeded its output limit of %u bytes.\n",
				(unsigned) index + 1, (unsigned) operation->Length );
		}
		else if ( ( operation->Read ) && ( ! operation->Variable ) && ( operation->Actual != operation->Length ) )
		{
			fprintf( stderr, "I3C command %u returned %u of %u requested bytes.\n",
				(unsigned) index + 1, (unsigned) operation->Actual, (unsigned) operation->Length );

			result = FALSE;
		}
		else
		{
			printf( "I3C command %u %s %u bytes.\n", (unsigned) index + 1,
				operation->Read ? "read" : "wrote", (unsigned) ( operation->Read ? operation->Actual : operation->Length ) );
			continue;
		}
		result = FALSE;
	}

	return ( result );
}

// --

static S32
SaveReads( const struct I3CTransfer *transfer )
{
	const struct I3COperation *operation;
	FILE *file;

	U32 index;
	U32 written;

	for ( index = 0; index < transfer->Count; index++ )
	{
		operation = &transfer->Operations[index];

		if ( ! operation->Read )
		{
			continue;
		}

		file = fopen( operation->Path, "wb" );

		if ( ! file )
		{
			fprintf( stderr, "Could not open I3C read output %s.\n", operation->Path );

			return ( FALSE );
		}

		written = fwrite( operation->Data, 1, operation->Actual, file );

		if ( ( fclose( file ) ) || ( written != operation->Actual ) )
		{
			fprintf( stderr, "Could not save I3C read output %s.\n", operation->Path );

			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

S32
Legacy_I3CPrivate( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	struct I3CTransfer transfer;

	U32 index;
	S32 complete;
	S32 result;

	memset( &transfer, 0, sizeof( transfer ) );

	transfer.RequestSize = I3C_TRANSFER_HEADER;
	transfer.ResponseSize = I3C_TRANSFER_HEADER;
	transfer.WireMax = I3C_TRANSFER_HEADER;
	result = FALSE;

	if ( ParseOperations( &transfer, argc, argv ) )
	{
		if ( Legacy_I3CPrepare( reg, target, FALSE ) )
		{
			complete = Run( reg, target, &transfer );

			result = Report( &transfer, complete ) && SaveReads( &transfer );
		}
	}
	else
	{
		fputs( "Use I3C read ADDRESS LENGTH OUTPUT, write ADDRESS INPUT, or transfer ADDRESS followed by read and write commands.\n", stderr );
	}

	for ( index = 0; index < transfer.Count; index++ )
	{
		free( transfer.Operations[index].Data );
	}

	free( transfer.Events.Data );

	return ( result );
}

// --
