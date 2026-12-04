
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "WireAdapter.h"
#include <devices/timer.h>
#include <time.h>

// --

#define WAMP_TRANSFER_CONTROL 0x80
#define WAMP_TRANSFER_BULK_INTERRUPT 0x81
#define WAMP_TRANSFER_RESULT 0x83
#define WAMP_TRANSFER_NOTIFY 0x93
#define WAMP_TRANSFER_LAST 0x80
#define WAMP_STATUS_RETRIED 0x47
#define WAMP_STATUS_ABORTED 0x88
#define WAMP_TRANSFER_SEGMENTS 128
#define WAMP_TRANSFER_LIMIT ( 1024U * 1024U )
#define WAMP_SEGMENT_LIMIT ( 32U * 1024U )
#define WAMP_TRANSFER_TIMEOUT 15000000ULL
#define WAMP_DRAIN_TIMEOUT 1000000ULL

struct WAMPTransfer
{
	struct USB2_Register *Register;
	struct USB2_EPResource *Input;
	struct USB2_EPResource *Output;
	struct USB2_EPResource *Notify;
	struct USB2_EPResource *Stalled;
	struct TimeRequest *Timer;
	struct MsgPort *TimerPort;

	U64 Deadline;
	U32 ID;
	U32 Available;
	U8 *SegmentData;
	U32 SegmentSize;
	U32 SegmentIndex;
	U32 PayloadPending;
	U32 ReadLength;
	U8 ReadEndpoint;
	S32 ResultPending;
	S32 HeaderSubmitted;
	S32 IOSubmitted;
	S32 ReadComplete;
	S32 ResultFramed;
	S32 WriteComplete;
	S32 Cancelled;
	S32 Detached;
};

// --

static U64
Now( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000U + time.tv_nsec / 1000U );
}

// --

static S32
OpenTransferTimer( struct WAMPTransfer *transfer )
{
	struct TimeRequest *request;

	transfer->TimerPort = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! transfer->TimerPort )
	{
		return ( FALSE );
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ),
		ASOIOR_ReplyPort, transfer->TimerPort, TAG_END );

	if ( ! request )
	{
		return ( FALSE );
	}

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, (PTR) request, 0 ) )
	{
		FreeSysObject( ASOT_IOREQUEST, request );

		return ( FALSE );
	}

	transfer->Timer = request;

	return ( TRUE );
}

// --

static S32
StartTransferTimer( struct WAMPTransfer *transfer, U32 duration )
{
	U64 now;

	now = Now();

	if ( ! now )
	{
		return ( FALSE );
	}

	transfer->Deadline = now + duration;
	transfer->Timer->Request.io_Command = TR_ADDREQUEST;
	transfer->Timer->Time.Seconds = duration / 1000000U;
	transfer->Timer->Time.Microseconds = duration % 1000000U;

	SendIO( &transfer->Timer->Request );

	return ( TRUE );
}

// --

static void
StopTransferTimer( struct WAMPTransfer *transfer )
{
	if ( ! CheckIO( &transfer->Timer->Request ) )
	{
		AbortIO( &transfer->Timer->Request );
	}

	WaitIO( &transfer->Timer->Request );
}

// --

static U32
LongWord( const U8 *data )
{
	return ( WAMP_Word( data ) | ( WAMP_Word( data + 2 ) << 16 ) );
}

// --

static void
PutLongWord( U8 *data, U32 value )
{
	data[0] = value;
	data[1] = value >> 8;
	data[2] = value >> 16;
	data[3] = value >> 24;
}

// --

static S32
CheckStop( struct WAMPTransfer *transfer, U32 signals )
{
	struct USB2_NotifyMessage *message;

	if ( signals & SIGBREAKF_CTRL_C )
	{
		transfer->Cancelled = TRUE;
	}

	while ( ( message = (PTR) GetMsg( transfer->Register->Stack_MsgPort ) ) )
	{
		if ( message->nm_Command == USBNC_Detached )
		{
			transfer->Detached = TRUE;
		}

		ReplyMsg( (PTR) message );
	}

	return ( ( transfer->Cancelled ) || ( transfer->Detached ) );
}

// --

static S32
TransferIO( struct WAMPTransfer *transfer, struct USB2_EPResource *resource, U8 *data, U32 size, S32 read )
{
	struct USB2_IORequest *io;

	U32 signals;
	U32 mask;
	U64 now;

	transfer->WriteComplete = FALSE;
	transfer->IOSubmitted = FALSE;
	transfer->ReadComplete = FALSE;

	signals = SetSignal( 0, SIGBREAKF_CTRL_C );

	if ( CheckStop( transfer, signals ) )
	{
		return ( -1 );
	}

	now = Now();

	if ( ( ! now ) || ( now >= transfer->Deadline ) || ( CheckIO( &transfer->Timer->Request ) ) )
	{
		return ( -1 );
	}

	io = resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = size;
	io->io_Actual = 0;
	io->io_AllowShortPackets = read;
	io->io_TimeOut = transfer->Deadline - now;
	mask = resource->MsgPortBit | transfer->Register->Stack_MsgPortBit | SIGBREAKF_CTRL_C |
		( 1UL << transfer->TimerPort->mp_SigBit );

	transfer->IOSubmitted = TRUE;

	SendIO( (PTR) io );

	while ( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( mask );

		if ( ( CheckStop( transfer, signals ) ) || ( CheckIO( &transfer->Timer->Request ) ) )
		{
			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	WaitIO( (PTR) io );

	io->io_Data = NULL;

	signals = SetSignal( 0, SIGBREAKF_CTRL_C );

	CheckStop( transfer, signals );

	if ( io->io_Error == USB2Err_Device_Detached )
	{
		transfer->Detached = TRUE;
	}
	else if ( io->io_Error == USB2Err_Host_Stall )
	{
		transfer->Stalled = resource;
	}

	transfer->ReadComplete = ( read ) && ( ! io->io_Error ) && ( io->io_Actual <= size );
	transfer->ReadLength = io->io_Actual;
	transfer->WriteComplete = ( ! read ) && ( ! io->io_Error ) && ( io->io_Actual == size );

	now = Now();

	return ( ( ( ! transfer->Cancelled ) && ( ! transfer->Detached ) && ( ! io->io_Error ) &&
		( io->io_Actual <= size ) && ( ( read ) || ( io->io_Actual == size ) ) &&
		( now ) && ( now < transfer->Deadline ) && ( ! CheckIO( &transfer->Timer->Request ) ) ) ? (S32) io->io_Actual : -1 );
}

// --

static S32
WaitResult( struct WAMPTransfer *transfer )
{
	U8 data[1024];
	U32 offset;
	U32 size;
	S32 length;

	while ( ! transfer->Available )
	{
		length = TransferIO( transfer, transfer->Notify, data, transfer->Notify->EndPointMax, TRUE );

		if ( transfer->ReadComplete )
		{
			length = transfer->ReadLength;
		}

		if ( length <= 0 )
		{
			return ( FALSE );
		}

		for ( offset = 0; offset < (U32) length; offset += size )
		{
			size = data[offset];

			if ( ( size < 2 ) || ( size > (U32) length - offset ) )
			{
				return ( FALSE );
			}

			if ( data[offset + 1] == WAMP_TRANSFER_NOTIFY )
			{
				// WUSB 1.0 names a bulk IN endpoint number in the notification.
				if ( ( size != 4 ) || ( ( data[offset + 2] | EPADR_Dir_In ) != transfer->ReadEndpoint ) ||
					( data[offset + 3] ) )
				{
					return ( FALSE );
				}

				transfer->Available++;
			}
		}
	}

	return ( TRUE );
}

// --

static S32
ReadResult( struct WAMPTransfer *transfer, U8 *result, S32 read )
{
	U32 actual;
	S32 length;

	if ( ! WaitResult( transfer ) )
	{
		return ( FALSE );
	}

	length = TransferIO( transfer, transfer->Input, result, 16, TRUE );

	// A failed submitted read may have consumed data even when io_Actual is zero.
	if ( transfer->IOSubmitted )
	{
		transfer->Available--;
		transfer->ResultPending = FALSE;
	}

	if ( ( ! transfer->ReadComplete ) || ( transfer->ReadLength != 16 ) ||
		( result[0] != 16 ) || ( result[1] != WAMP_TRANSFER_RESULT ) ||
		( LongWord( result + 2 ) != transfer->ID ) ||
		( ( result[10] & 0x7f ) != transfer->SegmentIndex ) || ( LongWord( result + 12 ) ) )
	{
		return ( FALSE );
	}

	actual = LongWord( result + 6 );

	if ( ( actual <= transfer->SegmentSize ) &&
		( ( ! result[11] ) || ( result[11] == WAMP_STATUS_RETRIED ) || ( result[11] == WAMP_STATUS_ABORTED ) ) )
	{
		transfer->ResultFramed = TRUE;
		transfer->PayloadPending = read ? actual : 0;
	}

	return ( length == 16 );
}

// --

static S32
ClearStall( struct WAMPTransfer *transfer )
{
	if ( transfer->Stalled )
	{
		if ( ! USB2_EPRes_Destall( transfer->Stalled ) )
		{
			return ( FALSE );
		}

		transfer->Stalled = NULL;
	}

	return ( TRUE );
}

// --

static S32
ReadPayload( struct WAMPTransfer *transfer )
{
	U32 size;
	S32 length;

	size = transfer->PayloadPending;

	if ( ! size )
	{
		return ( TRUE );
	}

	length = TransferIO( transfer, transfer->Input, transfer->SegmentData, size, TRUE );

	if ( transfer->IOSubmitted )
	{
		transfer->PayloadPending = 0;
		transfer->ResultFramed = ( transfer->ReadComplete ) && ( transfer->ReadLength == size );
	}

	return ( length == (S32) size );
}

// --

static S32
RecoverTransfer( struct WAMPTransfer *transfer, U16 pipe, S32 read )
{
	U8 result[16];
	S32 synchronized;

	if ( ( transfer->Detached ) || ( ! ClearStall( transfer ) ) ||
		( ! WAMP_PipeControl( transfer->Register, pipe, WAMP_RPIPE_ABORT, 0 ) ) ||
		( ( ! transfer->ResultPending ) && ( ! transfer->ResultFramed ) ) )
	{
		return ( FALSE );
	}

	if ( ! StartTransferTimer( transfer, WAMP_DRAIN_TIMEOUT ) )
	{
		return ( FALSE );
	}

	transfer->Cancelled = FALSE;

	if ( transfer->ResultPending )
	{
		ReadResult( transfer, result, read );
	}

	// ABORT_RPIPE may report inbound data acknowledged before the abort.
	if ( transfer->ResultFramed )
	{
		ReadPayload( transfer );
	}

	synchronized = ( transfer->ResultFramed ) && ( ! transfer->ResultPending ) &&
		( ! transfer->PayloadPending ) && ( ! transfer->Available );

	StopTransferTimer( transfer );

	return ( synchronized );
}

// --

static S32
TransferSegments( struct WAMPTransfer *transfer, U16 pipe, const U8 *setup,
	U8 *data, U32 length, U32 limit, S32 read )
{
	U8 request[24];
	U8 result[16];
	U32 header;
	U32 offset;
	U32 size;
	U32 actual;
	U32 segment;
	S32 last;
	S32 written;

	header = setup ? sizeof( request ) : 16;
	offset = 0;
	segment = 0;

	do
	{
		size = MIN( length - offset, limit );
		last = offset + size == length;

		memset( request, 0, sizeof( request ) );

		request[0] = header;
		request[1] = setup ? WAMP_TRANSFER_CONTROL : WAMP_TRANSFER_BULK_INTERRUPT;
		request[2] = pipe;
		request[3] = pipe >> 8;
		request[12] = segment | ( last ? WAMP_TRANSFER_LAST : 0 );

		PutLongWord( request + 4, transfer->ID );

		PutLongWord( request + 8, size );

		if ( setup )
		{
			request[13] = read;

			if ( ! segment )
			{
				memcpy( request + 16, setup, 8 );
			}
		}

		written = TransferIO( transfer, transfer->Output, request, header, FALSE );

		if ( transfer->IOSubmitted )
		{
			transfer->HeaderSubmitted = TRUE;
			transfer->ResultFramed = FALSE;
		}

		if ( ( written == (S32) header ) || ( transfer->WriteComplete ) )
		{
			transfer->SegmentData = data + offset;
			transfer->SegmentSize = size;
			transfer->SegmentIndex = segment;
			transfer->ResultPending = TRUE;
		}

		if ( written != (S32) header )
		{
			fputs( "Could not send the Wire Adapter transfer header.\n", stderr );

			return ( -1 );
		}

		if ( ( ! read ) && ( size ) &&
			( TransferIO( transfer, transfer->Output, data + offset, size, FALSE ) != (S32) size ) )
		{
			fputs( "Could not send the Wire Adapter transfer payload.\n", stderr );

			return ( -1 );
		}

		if ( ! ReadResult( transfer, result, read ) )
		{
			fputs( "Missing, malformed or unrelated Wire Adapter transfer result.\n", stderr );

			return ( -1 );
		}

		actual = LongWord( result + 6 );

		// 0x47 is a successful completion after a transaction retry.
		if ( ( result[11] ) && ( result[11] != WAMP_STATUS_RETRIED ) )
		{
			fprintf( stderr, "Wire Adapter transfer status $%02X after %lu bytes in this segment.\n",
				(unsigned) result[11], (unsigned long) actual );

			return ( -1 );
		}

		if ( ( actual > size ) || ( ( ! read ) && ( actual != size ) ) ||
			( ( ! last ) && ( result[10] & WAMP_TRANSFER_LAST ) && ( actual == size ) ) ||
			( ! ReadPayload( transfer ) ) )
		{
			fputs( "Invalid Wire Adapter segment length.\n", stderr );

			return ( -1 );
		}

		offset += actual;
		segment++;

		if ( actual < size )
		{
			break;
		}
	}
	while ( ! last );

	return ( offset );
}

// --

static S32
Execute( struct WAMPTransfer *transfer, U16 pipe, const U8 *setup, U8 *data, U32 length, U32 limit, S32 read )
{
	U64 now;
	S32 actual;

	now = Now();

	if ( ! now )
	{
		return ( -1 );
	}

	if ( ! transfer->ID )
	{
		transfer->ID = (U32) now ^ (U32) ( now >> 32 );
	}

	transfer->ID++;
	transfer->HeaderSubmitted = FALSE;

	if ( ! StartTransferTimer( transfer, WAMP_TRANSFER_TIMEOUT ) )
	{
		return ( -1 );
	}

	actual = TransferSegments( transfer, pipe, setup, data, length, limit, read );

	StopTransferTimer( transfer );

	if ( ( actual < 0 ) && ( transfer->HeaderSubmitted ) )
	{
		if ( RecoverTransfer( transfer, pipe, read ) )
		{
			fputs( "Remote-pipe abort completed and the result stream is synchronized.\n", stderr );
		}
		else if ( ! transfer->Detached )
		{
			if ( ! ClearStall( transfer ) )
			{
				fputs( "Could not clear the stalled Wire Adapter endpoint.\n", stderr );
			}

			fputs( "The result stream could not be synchronized. Reset the adapter before retrying.\n", stderr );
		}
	}

	return ( actual );
}

// --

static S32
ReadDescriptor( struct WAMPTransfer *transfer, U16 pipe, U8 type, U8 index, U8 *data, U32 size, U32 limit )
{
	U8 setup[8];

	setup[0] = REQTYPE_Read | REQTYPE_Standard | REQTYPE_Device;
	setup[1] = REQCODE_Get_Descriptor;
	setup[2] = index;
	setup[3] = type;
	setup[4] = 0;
	setup[5] = 0;
	setup[6] = size;
	setup[7] = size >> 8;

	return ( Execute( transfer, pipe, setup, data, size, limit, TRUE ) == (S32) size );
}

// --

static S32
ShowConfiguration( const U8 *data, U32 size )
{
	U32 offset;
	U32 length;
	U32 interfaces;
	U8 endpoints;
	S32 haveInterface;

	haveInterface = FALSE;
	interfaces = 0;
	endpoints = 0;
	offset = data[0];

	printf( "  Configuration %u, %u interfaces\n", (unsigned) data[5], (unsigned) data[4] );

	while ( offset < size )
	{
		length = data[offset];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( FALSE );
		}

		switch ( data[offset + 1] )
		{
			case DSCTYPE_Interface:
			{
				if ( ( length < 9 ) || ( endpoints ) )
				{
					return ( FALSE );
				}

				haveInterface = TRUE;
				endpoints = data[offset + 4];
				interfaces += data[offset + 3] == 0;

				printf( "    Interface %u alt %u, class %02X %02X %02X\n",
					(unsigned) data[offset + 2], (unsigned) data[offset + 3],
					(unsigned) data[offset + 5], (unsigned) data[offset + 6], (unsigned) data[offset + 7] );

				break;
			}

			case DSCTYPE_EndPoint:
			{
				if ( ( length < 7 ) || ( ! haveInterface ) || ( ! endpoints ) )
				{
					return ( FALSE );
				}

				endpoints--;

				printf( "      Endpoint $%02X, type %u, max packet $%04X, interval %u\n",
					(unsigned) data[offset + 2], (unsigned) ( data[offset + 3] & 3 ),
					(unsigned) WAMP_Word( data + offset + 4 ), (unsigned) data[offset + 6] );

				break;
			}
		}

		offset += length;
	}

	return ( ( ! endpoints ) && ( interfaces == data[4] ) );
}

// --

static S32
ProbeDevice( struct WAMPTransfer *transfer, U16 pipe, U32 limit )
{
	U8 header[18];
	U8 *config;
	U32 count;
	U32 index;
	U32 size;
	S32 valid;

	if ( ( ! ReadDescriptor( transfer, pipe, DSCTYPE_Device, 0, header, sizeof( header ), limit ) ) ||
		( header[0] != sizeof( header ) ) || ( header[1] != DSCTYPE_Device ) )
	{
		fputs( "Could not read the downstream device descriptor.\n", stderr );

		return ( FALSE );
	}

	count = header[17];

	printf( "Downstream device %04X:%04X, class %02X %02X %02X, %u configurations\n",
		(unsigned) WAMP_Word( header + 8 ), (unsigned) WAMP_Word( header + 10 ),
		(unsigned) header[4], (unsigned) header[5], (unsigned) header[6], (unsigned) count );

	for ( index = 0; index < count; index++ )
	{
		if ( ( ! ReadDescriptor( transfer, pipe, DSCTYPE_Configuration, index, header, 9, limit ) ) ||
			( header[0] != 9 ) || ( header[1] != DSCTYPE_Configuration ) )
		{
			return ( FALSE );
		}

		size = WAMP_Word( header + 2 );

		if ( ( size < 9 ) || ( size > limit * WAMP_TRANSFER_SEGMENTS ) )
		{
			return ( FALSE );
		}

		config = malloc( size );

		if ( ! config )
		{
			return ( FALSE );
		}

		valid = ( ReadDescriptor( transfer, pipe, DSCTYPE_Configuration, index, config, size, limit ) ) &&
			( ! memcmp( header, config, 9 ) ) && ( ShowConfiguration( config, size ) );

		free( config );

		if ( ! valid )
		{
			fprintf( stderr, "Could not read a valid downstream configuration at index %u.\n", (unsigned) index );

			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
ReadFile( const char *path, U8 *data, U32 limit )
{
	FILE *file;

	S32 length;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		perror( path );

		return ( -1 );
	}

	length = fread( data, 1, limit, file );

	if ( ( fgetc( file ) != EOF ) || ( ferror( file ) ) )
	{
		fprintf( stderr, "Could not read the entire file %s within the Wireless USB transfer limit.\n", path );

		length = -1;
	}

	fclose( file );

	return ( length );
}

// --

static S32
WriteFile( const char *path, const U8 *data, U32 length )
{
	FILE *file;

	S32 written;

	file = fopen( path, "wb" );

	if ( ! file )
	{
		perror( path );

		return ( FALSE );
	}

	written = fwrite( data, 1, length, file ) == length;

	if ( ( fclose( file ) ) || ( ! written ) )
	{
		fprintf( stderr, "Could not write %s.\n", path );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
OpenTransfer( struct WAMPTransfer *transfer, const struct LegacyTarget *target )
{
	if ( ( target->InputCount != 1 ) || ( target->OutputCount != 1 ) || ( ! target->InterruptIn ) )
	{
		return ( FALSE );
	}

	transfer->ReadEndpoint = target->Inputs[0];

	transfer->Notify = Legacy_InterruptInput( transfer->Register, target );

	transfer->Input = Legacy_BulkEndpoint( transfer->Register, target->Interface.IFC_Num, target->Inputs[0] );

	transfer->Output = Legacy_BulkEndpoint( transfer->Register, target->Interface.IFC_Num, target->Outputs[0] );

	return ( ( transfer->Notify ) && ( transfer->Input ) && ( transfer->Output ) &&
		( transfer->Notify->EndPointMax >= 4 ) && ( transfer->Notify->EndPointMax <= 1024 ) );
}

// --

S32
WAMP_Transfer( struct USB2_Register *reg, const struct LegacyTarget *target, U16 index, int argc, char **argv )
{
	struct WAMPTransfer transfer;

	const char *path;
	U8 descriptor[WAMP_RPIPE_DESCRIPTOR_SIZE];
	U8 setup[8];
	U8 status;
	U8 type;
	U8 block_code;
	U8 *data;
	U64 available;
	U32 packet;
	U32 length;
	U32 limit;
	S32 probe;
	S32 control;
	S32 read;
	S32 actual;
	S32 result;

	if ( ( ! WAMP_PipeStatus( reg, index, &status ) ) ||
		( ( status & 7 ) != ( WAMP_RPIPE_CONFIGURED | WAMP_RPIPE_IDLE ) ) ||
		( ! WAMP_PipeDescriptor( reg, index, descriptor ) ) )
	{
		fputs( "The remote pipe must be configured, idle and unpaused before transfer.\n", stderr );

		return ( FALSE );
	}

	type = descriptor[23] & 3;
	probe = ! strcmp( argv[0], "probe" );
	control = ! strcmp( argv[0], "control" );

	if ( probe )
	{
		if ( ( argc != 2 ) || ( type != EPATT_Type_Control ) || ( EPADR_Dir_Number( descriptor[14] ) ) )
		{
			fputs( "Probe requires a configured remote pipe targeting endpoint zero.\n", stderr );

			return ( FALSE );
		}

		length = 0;
		read = TRUE;
		path = NULL;
	}
	else if ( control )
	{
		if ( ( type != EPATT_Type_Control ) || ( ( argc != 3 ) && ( argc != 4 ) ) ||
			( ReadFile( argv[2], setup, sizeof( setup ) ) != sizeof( setup ) ) )
		{
			fputs( "Control transfer requires a control RPipe and an eight-byte USB setup file.\n", stderr );

			return ( FALSE );
		}

		length = WAMP_Word( setup + 6 );
		read = ( setup[0] & REQTYPE_Read ) != 0;
		path = argc == 4 ? argv[3] : NULL;

		if ( ( length != 0 ) != ( path != NULL ) )
		{
			fputs( "Supply a data file only when the setup packet has a data stage.\n", stderr );

			return ( FALSE );
		}
	}
	else
	{
		read = ! strcmp( argv[0], "read" );

		if ( ( ( type != EPATT_Type_Bulk ) && ( type != EPATT_Type_Interrupt ) ) ||
			( read != ( ( descriptor[14] & EPADR_Dir_In ) != 0 ) ) ||
			( ( read ) && ( ( argc != 4 ) || ( ! Legacy_Number( argv[2], WAMP_TRANSFER_LIMIT, &length ) ) ) ) ||
			( ( ! read ) && ( ( argc != 3 ) || ( strcmp( argv[0], "write" ) ) ) ) )
		{
			fputs( "Use read RPIPE LIMIT OUTPUT or write RPIPE INPUT with a matching bulk/interrupt RPipe.\n", stderr );

			return ( FALSE );
		}

		if ( ! read )
		{
			length = WAMP_TRANSFER_LIMIT;
		}

		path = argv[argc - 1];
	}

	packet = WAMP_Word( descriptor + 8 );
	block_code = target->Adapter[10];

	if ( ( ! packet ) || ( packet > WAMP_SEGMENT_LIMIT ) || ( ! block_code ) || ( block_code > 32 ) ||
		( ! WAMP_Word( descriptor + 4 ) ) )
	{
		fputs( "Invalid Wire Adapter maximum packet or block size.\n", stderr );

		return ( FALSE );
	}

	available = (U64) WAMP_Word( descriptor + 6 ) << ( block_code - 1 );
	limit = MIN( available, WAMP_SEGMENT_LIMIT );
	limit -= limit % packet;

	if ( ! limit )
	{
		fputs( "The remote pipe has insufficient buffering for a packet.\n", stderr );

		return ( FALSE );
	}

	data = probe ? NULL : malloc( MAX( 1U, length ) );

	if ( ( ! probe ) && ( ! data ) )
	{
		return ( FALSE );
	}

	result = FALSE;

	memset( &transfer, 0, sizeof( transfer ) );

	if ( ( ! read ) && ( path ) )
	{
		actual = ReadFile( path, data, length );

		if ( ( actual < 0 ) || ( ( control ) && ( (U32) actual != length ) ) )
		{
			goto bailout;
		}

		length = actual;
	}

	if ( length > limit * WAMP_TRANSFER_SEGMENTS )
	{
		fputs( "The transfer needs more than 128 remote-pipe segments.\n", stderr );

		goto bailout;
	}

	transfer.Register = reg;

	if ( ! OpenTransfer( &transfer, target ) )
	{
		fputs( "Could not open the Wire Adapter notification and data endpoints.\n", stderr );

		goto bailout;
	}

	if ( ! OpenTransferTimer( &transfer ) )
	{
		fputs( "Could not open timer.device for the Wire Adapter transfer.\n", stderr );

		goto bailout;
	}

	if ( probe )
	{
		result = ProbeDevice( &transfer, index, limit );

		goto bailout;
	}

	actual = Execute( &transfer, index, control ? setup : NULL, data, length, limit, read );

	if ( actual < 0 )
	{
		goto bailout;
	}

	if ( ( read ) && ( path ) && ( ! WriteFile( path, data, actual ) ) )
	{
		goto bailout;
	}

	printf( "Wire Adapter transferred %lu bytes.\n", (unsigned long) actual );

	result = TRUE;

bailout:
	if ( transfer.Timer )
	{
		CloseDevice( &transfer.Timer->Request );

		FreeSysObject( ASOT_IOREQUEST, transfer.Timer );
	}

	if ( transfer.TimerPort )
	{
		FreeSysObject( ASOT_PORT, transfer.TimerPort );
	}

	if ( transfer.Output )
	{
		USB2_EPRes_Release( transfer.Output );
	}

	if ( transfer.Input )
	{
		USB2_EPRes_Release( transfer.Input );
	}

	if ( transfer.Notify )
	{
		USB2_EPRes_Release( transfer.Notify );
	}

	free( data );

	return ( result );
}

// --
