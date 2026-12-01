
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
#define I3C_REPLY_CHUNK 16384U
#define I3C_RECEIVE_MIN 65536U

struct I3COperation
{
	const char *Path;
	U8 *Data;
	U32 Length;
	U32 Actual;
	U8 Status;
	S32 Read;
};

struct I3CTransfer
{
	struct I3COperation Operations[I3C_MAX_COMMANDS];
	U32 Address;
	U32 Rate;
	U32 Count;
	U32 Completed;
	U32 FirstID;
	U32 RequestSize;
	U32 ResponseSize;
	U32 WireMax;
};

// --

static U32
DWord( const U8 *data )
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

	*size = DWord( data );

	return ( TRUE );
}

// --

static void
PutDWord( U8 *data, U32 value )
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

static U64
Now( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 + 1 );
}

// --

static S32
TargetAddress( U32 address )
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
	U8 *table;
	U32 length;
	U32 flags;
	U32 offset;
	U32 matches;
	U32 rates;

	table = Legacy_I3CReadTable( reg, number, I3C_GET_CAPABILITY, &length );

	if ( ! table )
	{
		return ( FALSE );
	}

	rates = 0;

	if ( ( length == 4 ) && ( table[2] == 0 ) && ( table[3] == 0xff ) )
	{
		// The specification treats a missing capability table as basic I3C.
		rates = 1;
	}
	else if ( ( length >= 28 ) && ( ! table[3] ) && ( ( table[2] & 3 ) == I3C_CONTROLLER ) && ( table[24] & 1 ) )
	{
		rates = table[25] & 0x1f;

		if ( ( length >= 32 ) && ( table[25] & 0x20 ) && ( DWord( table + 28 ) ) )
		{
			rates |= 0x20;
		}

		if ( ( length >= 36 ) && ( table[25] & 0x40 ) && ( DWord( table + 32 ) ) )
		{
			rates |= 0x40;
		}
	}

	free( table );

	if ( ! rates )
	{
		fputs( "No supported SDR rate advertised by the I3C controller.\n", stderr );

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

	matches = 0;

	if ( ( ! table[2] ) && ( ! table[3] ) && ( ! ( ( length - 4 ) % I3C_TARGET_ENTRY_SIZE ) ) )
	{
		for ( offset = 4; offset < length; offset += I3C_TARGET_ENTRY_SIZE )
		{
			flags = DWord( table + offset );

			if ( ( flags & 0xff ) == transfer->Address )
			{
				if ( flags & 0x00f00000U )
				{
					matches = 0;
					break;
				}

				matches++;
			}
		}
	}

	free( table );

	if ( matches != 1 )
	{
		fprintf( stderr, "Address 0x%02X is not a unique I3C target in the current table.\n", (unsigned) transfer->Address );

		return ( FALSE );
	}

	return ( TRUE );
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
ParseOperations( struct I3CTransfer *transfer, int argc, char **argv )
{
	struct I3COperation *operation;

	U32 available;
	U32 index;
	const char *verb;
	S32 list;

	if ( ( argc < 3 ) || ( ! Legacy_Number( argv[1], 127, &transfer->Address ) ) || ( ! TargetAddress( transfer->Address ) ) )
	{
		return ( FALSE );
	}

	available = LEGACY_LIMIT;
	list = ! strcmp( argv[0], "transfer" );
	verb = list ? argv[2] : argv[0];
	argv += list ? 3 : 2;
	argc -= list ? 3 : 2;

	while ( transfer->Count < I3C_MAX_COMMANDS )
	{
		operation = &transfer->Operations[transfer->Count++];
		operation->Status = I3C_UNCONFIRMED;

		if ( ( ! strcmp( verb, "read" ) ) && ( argc >= 2 ) )
		{
			operation->Read = TRUE;
			operation->Path = argv[1];

			for ( index = 0; index + 1 < transfer->Count; index++ )
			{
				if ( ( transfer->Operations[index].Read ) && ( ! strcasecmp( transfer->Operations[index].Path, operation->Path ) ) )
				{
					fputs( "Choose a separate output file for each I3C read.\n", stderr );

					return ( FALSE );
				}
			}

			if ( ( ! Legacy_Number( argv[0], available, &operation->Length ) ) || ( ! operation->Length ) )
			{
				return ( FALSE );
			}

			operation->Data = malloc( operation->Length );

			if ( ! operation->Data )
			{
				return ( FALSE );
			}

			argv += 2;
			argc -= 2;
		}
		else if ( ( ! strcmp( verb, "write" ) ) && ( argc >= 1 ) )
		{
			if ( ! LoadOperation( operation, argv[0], available ) )
			{
				fprintf( stderr, "Could not load I3C write input %s within the remaining payload limit.\n", argv[0] );

				return ( FALSE );
			}

			argv++;
			argc--;
		}
		else
		{
			return ( FALSE );
		}

		available -= operation->Length;
		transfer->RequestSize += I3C_COMMAND_BLOCK;
		transfer->ResponseSize += I3C_RESPONSE_HEADER + I3C_RESPONSE_DESCRIPTOR;
		transfer->WireMax += I3C_RESPONSE_HEADER + I3C_RESPONSE_DESCRIPTOR;

		if ( operation->Read )
		{
			transfer->ResponseSize += Aligned( operation->Length );
			// A byte can occupy its own padded in-progress response block.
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

		verb = *argv++;
		argc--;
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
		flags = ( transfer->Address << 8 ) | ( transfer->Rate << 21 ) | ( operation->Read ? I3C_COMMAND_READ : 0 );

		PutDWord( data, ( transfer->FirstID + index ) | ( operation->Read ? 0 : I3C_REQUEST_DATA ) );

		PutDWord( data + 4, flags );

		PutDWord( data + 12, operation->Length );

		data += I3C_COMMAND_BLOCK;

		if ( ! operation->Read )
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

	header = DWord( data );

	if ( header & 3 )
	{
		// An unrelated interrupt or vendor transfer is not a command response.
		return ( TRUE );
	}

	if ( ( header ) || ( size < I3C_TRANSFER_HEADER + I3C_RESPONSE_HEADER ) )
	{
		return ( FALSE );
	}

	id = DWord( data + I3C_TRANSFER_HEADER ) & 0xffff;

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

		header = DWord( data + offset );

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

		descriptor = DWord( data + offset );

		if ( ( descriptor & 0x0fc00000U ) || ( DWord( data + offset + 4 ) ) )
		{
			return ( FALSE );
		}

		offset += I3C_RESPONSE_DESCRIPTOR;
		length = descriptor & I3C_LENGTH_MASK;
		code = descriptor >> 28;
		padded = Aligned( length );

		if ( ( padded > size - offset ) || ( ( length != 0 ) != ( ( header & I3C_RESPONSE_DATA ) != 0 ) ) ||
			( ( length ) && ( ! operation->Read ) ) || ( length > operation->Length - operation->Actual ) ||
			( ( code == I3C_PENDING ) && ( ! length ) ) )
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

		failed = status != 0;
	}

	return ( TRUE );
}

// --

static S32
ReadTransfer( struct USB2_EPResource *in, U8 *response, U32 capacity, U64 deadline )
{
	U64 now;
	U32 received;
	U32 size;
	S32 amount;

	received = 0;

	do
	{
		now = Now();

		if ( ( ! now ) || ( now >= deadline ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
		{
			return ( -1 );
		}

		size = capacity - received;

		if ( size > I3C_REPLY_CHUNK )
		{
			size = I3C_REPLY_CHUNK - I3C_REPLY_CHUNK % in->EndPointMax;
		}

		amount = Legacy_BulkTransferTimeout( in, response + received, size, TRUE, deadline - now );

		if ( ( amount < 0 ) || ( (U32) amount > size ) )
		{
			return ( -1 );
		}

		received += amount;

		if ( (U32) amount < size )
		{
			return ( received );
		}
	}
	while ( received < capacity );

	return ( -1 );
}

// --

static S32
Exchange( struct I3CTransfer *transfer, struct USB2_EPResource *in, struct USB2_EPResource *out, USB2_ID interface )
{
	char marker[48];
	char pending[4];
	U8 *request;
	U8 *response;
	U64 now;
	U64 deadline;
	U32 capacity;
	S32 found;
	S32 actual;
	S32 result;

	if ( ( ! in->EndPointMax ) || ( in->EndPointMax > I3C_REPLY_CHUNK ) )
	{
		return ( FALSE );
	}

	snprintf( marker, sizeof( marker ), USB2_ENV( "USB2-I3C-%016llX" ), (unsigned long long) interface );

	found = GetVar( marker, pending, sizeof( pending ), GVF_GLOBAL_ONLY );

	if ( found >= 0 )
	{
		fputs( "A previous I3C request is unresolved. Reconnect the controller before issuing more commands.\n", stderr );

		return ( FALSE );
	}

	if ( ! USB2_EnvMissing( IDOS, found ) )
	{
		fputs( "Could not check the outstanding I3C request record in ENV:USB2.\n", stderr );

		return ( FALSE );
	}

	capacity = transfer->WireMax > I3C_RECEIVE_MIN ? transfer->WireMax : I3C_RECEIVE_MIN;
	capacity += in->EndPointMax - capacity % in->EndPointMax;
	result = FALSE;

	request = calloc( 1, transfer->RequestSize );

	response = malloc( capacity );

	if ( ( ! request ) || ( ! response ) )
	{
		goto bailout;
	}

	now = Now();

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
	if ( ! USB2_SetEnv( IDOS, marker, "1", 1, GVF_GLOBAL_ONLY ) )
	{
		fputs( "Could not record the outstanding I3C request in ENV:USB2.\n", stderr );

		goto bailout;
	}

	if ( Legacy_BulkTransfer( out, request, transfer->RequestSize, FALSE ) != (S32) transfer->RequestSize )
	{
		goto bailout;
	}

	now = Now();

	if ( ! now )
	{
		goto bailout;
	}

	deadline = now + I3C_REPLY_TIMEOUT;

	while ( transfer->Completed < transfer->Count )
	{
		actual = ReadTransfer( in, response, capacity, deadline );

		if ( ( actual < 0 ) || ( ( actual ) && ( ! Decode( transfer, response, actual ) ) ) )
		{
			goto bailout;
		}
	}

	if ( ! CheckOrder( transfer ) )
	{
		fputs( "I3C command results disagree with the stop-on-error policy.\n", stderr );

		goto bailout;
	}

	if ( ! DeleteVar( marker, GVF_GLOBAL_ONLY ) )
	{
		fputs( "Could not clear the I3C request record in ENV:USB2.\n", stderr );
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

	if ( ! Controller( reg, number, transfer ) )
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
		else if ( ( operation->Read ) && ( operation->Actual != operation->Length ) )
		{
			fprintf( stderr, "I3C command %u returned %u of %u requested bytes.\n",
				(unsigned) index + 1, (unsigned) operation->Actual, (unsigned) operation->Length );

			result = FALSE;
		}
		else
		{
			printf( "I3C command %u %s %u bytes.\n", (unsigned) index + 1,
				operation->Read ? "read" : "wrote", (unsigned) operation->Length );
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
Legacy_I3CPrivate( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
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
		complete = Run( reg, target, &transfer );

		result = Report( &transfer, complete ) && SaveReads( &transfer );
	}
	else
	{
		fputs( "Use I3C read ADDRESS LENGTH OUTPUT, write ADDRESS INPUT, or transfer ADDRESS followed by read and write commands.\n", stderr );
	}

	for ( index = 0; index < transfer.Count; index++ )
	{
		free( transfer.Operations[index].Data );
	}

	return ( result );
}

// --
