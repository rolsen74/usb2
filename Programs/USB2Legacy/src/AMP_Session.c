
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

#include <ctype.h>
#include <proto/dos.h>
#include <time.h>

// --

#define AMP_COMMAND_SIZE 258U
#define AMP_EVENT_SIZE 257U
#define AMP_ACL_SIZE ( LEGACY_LIMIT + 4U )
#define AMP_ASSOC_FRAGMENT 248U
#define AMP_EVENT_QUEUE 8U
#define AMP_READS 12U
#define AMP_WAIT_DEFAULT_MS 5120U
#define AMP_WAIT_MAX_MS 41000U
#define AMP_KEY_MAX 32U
#define AMP_PHYSICAL_COMPLETE 0x40
#define AMP_CHANNEL_SELECTED 0x41
#define AMP_PHYSICAL_DISCONNECTED 0x42

struct AMPEvent
{
	U32 Length;
	U8 Bytes[AMP_EVENT_SIZE];
};

struct AMPSession
{
	struct USB2_Register *Registration;
	struct USB2_EPResource *Input;
	struct USB2_EPResource *Output;
	struct USB2_EPResource *Events;
	struct AMPEvent Queued[AMP_EVENT_QUEUE];

	U32 Count;
	U32 WaitMS;
	U16 Interface;
	U16 MaxAssoc;
	U8 Credits;
	U8 PhysicalHandle;
	U8 UsedHandles[32];
	U8 CommandStatus;
	S32 CommandSent;
	S32 PhysicalCompleteSeen;
	S32 PhysicalDisconnected;
	S32 Detached;
	S32 Closing;
};

// --

static U16
Word( const U8 *bytes )
{
	return ( bytes[0] | ( (U16) bytes[1] << 8 ) );
}

// --

static S32
Save( const char *path, const U8 *data, U32 size )
{
	FILE *file;

	S32 success;

	file = fopen( path, "wb" );

	if ( ! file )
	{
		fprintf( stderr, "Could not open AMP output file %s.\n", path );

		return ( FALSE );
	}

	success = fwrite( data, 1, size, file ) == size;

	if ( fclose( file ) || ( ! success ) )
	{
		fprintf( stderr, "Could not write AMP output file %s.\n", path );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static U32
Load( const char *path, U8 *data, U32 capacity )
{
	FILE *file;

	U32 length;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		fprintf( stderr, "Could not open AMP input file %s.\n", path );

		return ( 0 );
	}

	length = fread( data, 1, capacity, file );

	if ( ( fgetc( file ) != EOF ) || ( ferror( file ) ) )
	{
		length = 0;
	}

	fclose( file );

	if ( ! length )
	{
		fprintf( stderr, "AMP input file is empty, oversized, or unreadable: %s.\n", path );
	}

	return ( length );
}

// --

static S32
Attached( struct AMPSession *session )
{
	struct USB2_NotifyMessage *message;


	while ( ( message = (PTR) GetMsg( session->Registration->Stack_MsgPort ) ) )
	{
		if ( message->nm_Command == USBNC_Detached )
		{
			session->Detached = TRUE;
		}

		ReplyMsg( (PTR) message );
	}

	return ( ! session->Detached );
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

	return ( (U64) time.tv_sec * 1000000U + time.tv_nsec / 1000U );
}

// --

static S32
ReadEvent( struct AMPSession *session, struct AMPEvent *event, U64 deadline )
{
	struct USB2_IORequest *io;

	U64 now;
	U32 actual;
	U32 mask;
	U32 signals;
	S32 error;
	S32 cancelled;

	io = session->Events->IORequests[0];
	mask = session->Events->MsgPortBit | session->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	for ( ;; )
	{
		if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) || ( ! Attached( session ) ) )
		{
			return ( FALSE );
		}

		now = Now();

		if ( ( ! now ) || ( now >= deadline ) )
		{
			fputs( "Timed out waiting for an AMP HCI event.\n", stderr );

			return ( FALSE );
		}

		io->io_Command = CMD_READ;
		io->io_Data = event->Bytes;
		io->io_Length = sizeof( event->Bytes );
		io->io_Actual = 0;
		io->io_TimeOut = MIN( LEGACY_TIMEOUT, deadline - now );
		io->io_AllowShortPackets = TRUE;
		cancelled = FALSE;

		SendIO( (PTR) io );

		while ( ! CheckIO( (PTR) io ) )
		{
			signals = Wait( mask );

			cancelled = ( signals & SIGBREAKF_CTRL_C ) || ( ! Attached( session ) );

			if ( cancelled )
			{
				if ( ! CheckIO( (PTR) io ) )
				{
					AbortIO( (PTR) io );
				}

				break;
			}
		}

		error = WaitIO( (PTR) io );

		io->io_Data = NULL;
		actual = io->io_Actual;

		if ( ( cancelled ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) || ( ! Attached( session ) ) )
		{
			return ( FALSE );
		}

		if ( ! error )
		{
			now = Now();

			if ( ( ! now ) || ( now >= deadline ) )
			{
				fputs( "Timed out waiting for an AMP HCI event.\n", stderr );

				return ( FALSE );
			}

			break;
		}

		if ( ( error != USB2Err_Host_Timeout ) || ( actual ) )
		{
			fprintf( stderr, "AMP event read failed (USB error %ld).\n", (long) error );

			return ( FALSE );
		}
	}

	if ( ( actual < 2 ) || ( actual != 2U + event->Bytes[1] ) ||
		( ( event->Bytes[0] == 0x0e ) && ( actual < 5 ) ) ||
		( ( event->Bytes[0] == 0x0f ) && ( actual != 6 ) ) )
	{
		fputs( "Malformed AMP HCI event.\n", stderr );

		return ( FALSE );
	}

	event->Length = actual;

	if ( event->Bytes[0] == 0x0e )
	{
		session->Credits = event->Bytes[2];
	}
	else if ( event->Bytes[0] == 0x0f )
	{
		session->Credits = event->Bytes[3];
	}
	else if ( ( session->PhysicalHandle ) && ( actual == 4 ) && ( event->Bytes[0] == AMP_PHYSICAL_COMPLETE ) &&
		( event->Bytes[3] == session->PhysicalHandle ) )
	{
		session->PhysicalCompleteSeen = TRUE;
	}
	else if ( ( session->PhysicalHandle ) && ( actual == 5 ) && ( event->Bytes[0] == AMP_PHYSICAL_DISCONNECTED ) &&
		( ! event->Bytes[2] ) && ( event->Bytes[3] == session->PhysicalHandle ) )
	{
		session->PhysicalDisconnected = TRUE;
	}

	return ( TRUE );
}

// --

static S32
MatchEvent( const struct AMPEvent *event, U8 wanted, U8 handle )
{
	if ( ! wanted )
	{
		return ( TRUE );
	}

	if ( event->Bytes[0] != wanted )
	{
		return ( FALSE );
	}

	if ( ! handle )
	{
		return ( TRUE );
	}

	switch ( wanted )
	{
		case AMP_CHANNEL_SELECTED: return ( ( event->Length == 3 ) && ( event->Bytes[2] == handle ) );
		case AMP_PHYSICAL_COMPLETE: return ( ( event->Length == 4 ) && ( event->Bytes[3] == handle ) );
		case AMP_PHYSICAL_DISCONNECTED: return ( ( event->Length == 5 ) && ( event->Bytes[3] == handle ) );
		default: return ( FALSE );
	}
}

// --

static S32
ManagedEvent( const struct AMPEvent *event, U8 handle )
{
	return ( ( handle ) && ( event->Bytes[0] ) && ( MatchEvent( event, event->Bytes[0], handle ) ) );
}

// --

static S32
KeepEvent( struct AMPSession *session, const struct AMPEvent *event )
{
	const U8 *bytes;

	bytes = event->Bytes;

	// An opcode of zero grants command credits without completing a command.
	if ( ( ( bytes[0] == 0x0e ) && ( ! Word( bytes + 3 ) ) ) ||
		( ( bytes[0] == 0x0f ) && ( ! Word( bytes + 4 ) ) ) )
	{
		return ( TRUE );
	}

	if ( ( session->Closing ) &&
		( ! ManagedEvent( event, session->PhysicalHandle ) ) )
	{
		return ( TRUE );
	}

	if ( session->Count == AMP_EVENT_QUEUE )
	{
		if ( session->Closing )
		{
			return ( TRUE );
		}

		fputs( "AMP event queue full. Read events before issuing more commands.\n", stderr );

		return ( FALSE );
	}

	session->Queued[session->Count++] = *event;

	return ( TRUE );
}

// --

static S32
NextEvent( struct AMPSession *session, U8 wanted, U8 handle, struct AMPEvent *event )
{
	U64 deadline;
	U32 idx;

	for ( idx = 0; idx < session->Count; idx++ )
	{
		if ( ( MatchEvent( session->Queued + idx, wanted, handle ) ) &&
			( ( handle ) || ( ! ManagedEvent( session->Queued + idx, session->PhysicalHandle ) ) ) )
		{
			*event = session->Queued[idx];
			session->Count--;

			memmove( session->Queued + idx, session->Queued + idx + 1,
				( session->Count - idx ) * sizeof( *event ) );

			return ( TRUE );
		}
	}

	deadline = Now() + (U64) session->WaitMS * 1000U;

	for ( ;; )
	{
		if ( ! ReadEvent( session, event, deadline ) )
		{
			return ( FALSE );
		}

		if ( ( MatchEvent( event, wanted, handle ) ) &&
			( ( handle ) || ( ! ManagedEvent( event, session->PhysicalHandle ) ) ) )
		{
			return ( TRUE );
		}

		if ( ! KeepEvent( session, event ) )
		{
			return ( FALSE );
		}
	}
}

// --

static S32
Command( struct AMPSession *session, U8 *command, U32 length, struct AMPEvent *event )
{
	const U8 *bytes;

	U64 deadline;
	U32 tries;
	U16 opcode;
	U8 status;

	session->CommandSent = FALSE;
	session->CommandStatus = 0;

	if ( ( length < 3 ) || ( length != 3U + command[2] ) )
	{
		fputs( "Invalid AMP HCI command length.\n", stderr );

		return ( FALSE );
	}

	opcode = Word( command );

	if ( ! opcode )
	{
		return ( FALSE );
	}

	deadline = Now() + LEGACY_TIMEOUT;

	for ( tries = 0; ( ! session->Credits ) && ( tries < AMP_READS ); tries++ )
	{
		if ( ( ! ReadEvent( session, event, deadline ) ) || ( ! KeepEvent( session, event ) ) )
		{
			return ( FALSE );
		}
	}

	if ( ! session->Credits )
	{
		fputs( "The AMP controller has no HCI command credits.\n", stderr );

		return ( FALSE );
	}

	// The controller may receive the command even if the transfer reports an error.
	session->CommandSent = TRUE;

	if ( Legacy_Control( session->Registration, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x2b, 0, session->Interface, command, length ) != (S32) length )
	{
		fputs( "AMP HCI command transfer failed.\n", stderr );

		return ( FALSE );
	}

	session->Credits--;

	deadline = Now() + LEGACY_TIMEOUT;

	for ( tries = 0; tries < AMP_READS; tries++ )
	{
		if ( ! ReadEvent( session, event, deadline ) )
		{
			return ( FALSE );
		}

		bytes = event->Bytes;

		if ( ( bytes[0] == 0x0e ) && ( Word( bytes + 3 ) == opcode ) && ( event->Length >= 6 ) )
		{
			status = bytes[5];
		}
		else if ( ( bytes[0] == 0x0f ) && ( Word( bytes + 4 ) == opcode ) )
		{
			status = bytes[2];
		}
		else if ( KeepEvent( session, event ) )
		{
			continue;
		}
		else
		{
			return ( FALSE );
		}

		session->CommandStatus = status;

		if ( status )
		{
			fprintf( stderr, "AMP HCI command $%04X failed (status $%02X).\n",
				(unsigned) opcode, (unsigned) status );
		}

		return ( ! status );
	}

	fputs( "No matching AMP HCI command response.\n", stderr );

	return ( FALSE );
}

// --

static S32
GetLimits( struct AMPSession *session )
{
	struct AMPEvent event;

	U8 command[] = { 0x09, 0x14, 0 };

	if ( ( ! Command( session, command, sizeof( command ), &event ) ) ||
		( event.Bytes[0] != 0x0e ) || ( event.Length != 36 ) )
	{
		fputs( "Could not read the AMP controller limits.\n", stderr );

		return ( FALSE );
	}

	session->MaxAssoc = Word( event.Bytes + 26 );

	return ( TRUE );
}

// --

static S32
ReadAssoc( struct AMPSession *session, U8 handle, U16 limit, const char *path, U8 *data )
{
	struct AMPEvent event;

	U8 command[8];
	U32 used;
	U32 total;
	U32 fragment;
	U32 remaining;

	used = 0;
	total = 0;
	command[0] = 0x0a;
	command[1] = 0x14;
	command[2] = 5;
	command[3] = handle;
	command[6] = limit;
	command[7] = limit >> 8;

	for ( ;; )
	{
		command[4] = used;
		command[5] = used >> 8;

		if ( ( ! Command( session, command, sizeof( command ), &event ) ) ||
			( event.Bytes[0] != 0x0e ) || ( event.Length <= 9 ) || ( event.Bytes[6] != handle ) )
		{
			break;
		}

		remaining = Word( event.Bytes + 7 );
		fragment = event.Length - 9;

		if ( ( ! remaining ) || ( remaining > limit - used ) || ( fragment > remaining ) ||
			( fragment > AMP_ASSOC_FRAGMENT ) ||
			( ( used ) && ( total != used + remaining ) ) )
		{
			break;
		}

		total = used + remaining;

		memcpy( data + used, event.Bytes + 9, fragment );

		used += fragment;

		if ( used == total )
		{
			return ( Save( path, data, used ) );
		}
	}

	fputs( "Incomplete or malformed local AMP association.\n", stderr );

	return ( FALSE );
}

// --

static S32
WriteAssoc( struct AMPSession *session, U8 handle, const U8 *data, U32 size )
{
	struct AMPEvent event;

	U8 command[8 + AMP_ASSOC_FRAGMENT];
	U32 used;
	U32 remaining;
	U32 fragment;

	command[0] = 0x0b;
	command[1] = 0x14;
	command[3] = handle;

	for ( used = 0; used < size; used += fragment )
	{
		remaining = size - used;
		fragment = MIN( remaining, AMP_ASSOC_FRAGMENT );
		command[2] = 5 + fragment;
		command[4] = used;
		command[5] = used >> 8;
		command[6] = remaining;
		command[7] = remaining >> 8;

		memcpy( command + 8, data + used, fragment );

		if ( ( ! Command( session, command, 8 + fragment, &event ) ) ||
			( event.Bytes[0] != 0x0e ) || ( event.Length != 7 ) || ( event.Bytes[6] != handle ) )
		{
			fputs( "The controller did not confirm the remote AMP association fragment.\n", stderr );

			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static void
DropScriptEvents( struct AMPSession *session )
{
	U32 read;
	U32 keep;

	keep = 0;

	for ( read = 0; read < session->Count; read++ )
	{
		if ( ManagedEvent( session->Queued + read, session->PhysicalHandle ) )
		{
			session->Queued[keep++] = session->Queued[read];
		}
	}

	session->Count = keep;
}

// --

static void
ReleasePhysical( struct AMPSession *session )
{
	U32 read;
	U32 keep;

	keep = 0;

	for ( read = 0; read < session->Count; read++ )
	{
		if ( ! ManagedEvent( session->Queued + read, session->PhysicalHandle ) )
		{
			session->Queued[keep++] = session->Queued[read];
		}
	}

	session->Count = keep;
	session->PhysicalHandle = 0;
	session->PhysicalCompleteSeen = FALSE;
	session->PhysicalDisconnected = FALSE;
}

// --

static S32
StopPhysical( struct AMPSession *session )
{
	struct AMPEvent event;

	U8 command[5];
	U8 handle;

	handle = session->PhysicalHandle;
	command[0] = 0x37;
	command[1] = 0x04;
	command[2] = 2;
	command[3] = handle;
	command[4] = 0x13;

	if ( ! session->PhysicalDisconnected )
	{
		if ( ! Command( session, command, sizeof( command ), &event ) )
		{
			// Unknown Connection Identifier means the controller has no link to tear down.
			if ( session->CommandStatus != 0x02 )
			{
				return ( FALSE );
			}
		}
		else
		{
			if ( ( event.Bytes[0] != 0x0f ) ||
				( ! NextEvent( session, AMP_PHYSICAL_DISCONNECTED, handle, &event ) ) || ( event.Bytes[2] ) )
			{
				return ( FALSE );
			}

			// Cancelling an unfinished setup yields a completion after disconnection.
			if ( ( ! session->PhysicalCompleteSeen ) &&
				( ( ! NextEvent( session, AMP_PHYSICAL_COMPLETE, handle, &event ) ) || ( event.Bytes[2] != 0x02 ) ) )
			{
				return ( FALSE );
			}
		}
	}

	ReleasePhysical( session );

	return ( TRUE );
}

// --

static S32
StartPhysical( struct AMPSession *session, U8 handle, S32 accept, const char *key, const U8 *assoc, U32 size )
{
	struct AMPEvent event;

	// Page 2 starts with all events disabled after reset.
	U8 mask[11];
	U8 command[6 + AMP_KEY_MAX];
	U32 length;
	U32 byte;
	U8 handleBit;
	S32 started;

	handleBit = 1U << ( handle & 7 );

	if ( ( session->PhysicalHandle ) || ( session->UsedHandles[handle >> 3] & handleBit ) || ( ! size ) )
	{
		return ( FALSE );
	}

	memset( mask, 0, sizeof( mask ) );

	mask[0] = 0x63;
	mask[1] = 0x0c;
	mask[2] = 8;
	mask[3] = 7;

	if ( ( ! Command( session, mask, sizeof( mask ), &event ) ) || ( event.Bytes[0] != 0x0e ) )
	{
		fputs( "Could not enable HCI physical link events.\n", stderr );

		return ( FALSE );
	}

	length = Load( key, command + 5, 1 + AMP_KEY_MAX );
	started = FALSE;

	if ( ( length >= 2 ) && ( ( command[5] == 4 ) || ( command[5] == 5 ) ) )
	{
		command[0] = accept ? 0x36 : 0x35;
		command[1] = 0x04;
		command[2] = 2 + length;
		command[3] = handle;
		command[4] = length - 1;

		started = ( Command( session, command, 5 + length, &event ) ) && ( event.Bytes[0] == 0x0f );

		if ( ( session->CommandSent ) && ( ! session->CommandStatus ) )
		{
			session->PhysicalHandle = handle;
			session->UsedHandles[handle >> 3] |= handleBit;
		}
	}

	for ( byte = 0; byte < sizeof( command ); byte++ )
	{
		( (volatile U8 *) command )[byte] = 0;
	}

	if ( ! started )
	{
		fputs( "Could not start the AMP physical link. Check the controller status and dedicated key file.\n", stderr );

		return ( FALSE );
	}

	return ( WriteAssoc( session, handle, assoc, size ) );
}

// --

static char *
Argument( char *word )
{
	while ( ( *word ) && ( ! isspace( (unsigned char) *word ) ) )
	{
		word++;
	}

	while ( ( *word ) && ( isspace( (unsigned char) *word ) ) )
	{
		*word++ = 0;
	}

	return ( word );
}

// --

static S32
Operation( struct AMPSession *session, char *line, U8 *data )
{
	struct AMPEvent event;

	char *path;
	char *arg;
	S32 actual;
	U32 count;
	U32 index;
	U32 length;
	U32 limit;

	path = Argument( line );

	if ( ( ! *path ) && ( session->PhysicalHandle ) )
	{
		if ( ! strcmp( line, "physical-wait" ) )
		{
			if ( ! NextEvent( session, AMP_PHYSICAL_COMPLETE, session->PhysicalHandle, &event ) )
			{
				return ( FALSE );
			}

			if ( event.Bytes[2] )
			{
				ReleasePhysical( session );

				fprintf( stderr, "AMP physical link failed (HCI status $%02X).\n", (unsigned) event.Bytes[2] );

				return ( FALSE );
			}

			printf( "AMP physical handle $%02X connected.\n", (unsigned) session->PhysicalHandle );

			return ( TRUE );
		}

		if ( ! strcmp( line, "physical-stop" ) )
		{
			return ( StopPhysical( session ) );
		}
	}

	if ( ! *path )
	{
		return ( FALSE );
	}

	if ( ! strcmp( line, "timeout" ) )
	{
		if ( ( ! Legacy_Number( path, AMP_WAIT_MAX_MS, &limit ) ) || ( ! limit ) )
		{
			return ( FALSE );
		}

		session->WaitMS = limit;

		return ( TRUE );
	}

	if ( ! strcmp( line, "command" ) )
	{
		length = Load( path, data, AMP_COMMAND_SIZE );

		if ( length < 3 )
		{
			return ( FALSE );
		}

		if ( ( session->PhysicalHandle ) && ( ( Word( data ) == 0x0c03 ) ||
			( ( Word( data ) == 0x0c63 ) && ( ( length != 11 ) || ( ( data[3] & 7 ) != 7 ) ) ) ) )
		{
			fputs( "Stop the managed AMP link before changing its controller state.\n", stderr );

			return ( FALSE );
		}

		if ( ! Command( session, data, length, &event ) )
		{
			return ( FALSE );
		}

		fputs( "AMP HCI event", stdout );

		for ( index = 0; index < event.Length; index++ )
		{
			printf( " %02X", (unsigned) event.Bytes[index] );
		}

		putchar( '\n' );

		return ( TRUE );
	}

	if ( ! strcmp( line, "event" ) )
	{
		return ( ( NextEvent( session, 0, 0, &event ) ) && ( Save( path, event.Bytes, event.Length ) ) );
	}

	if ( ! strcmp( line, "send" ) )
	{
		length = Load( path, data, AMP_ACL_SIZE );

		if ( ( length < 4 ) || ( length != 4U + Word( data + 2 ) ) )
		{
			fputs( "Expected one complete HCI ACL packet in the AMP input file.\n", stderr );

			return ( FALSE );
		}

		actual = Legacy_BulkTransfer( session->Output, data, length, FALSE );

		return ( actual == (S32) length );
	}

	arg = path;
	path = Argument( arg );

	if ( ! strcmp( line, "receive" ) )
	{
		if ( ( ! Legacy_Number( arg, AMP_ACL_SIZE, &count ) ) || ( count < 4 ) || ( ! *path ) )
		{
			return ( FALSE );
		}

		actual = Legacy_BulkTransfer( session->Input, data, count, TRUE );

		if ( ( actual < 4 ) || ( actual != 4 + Word( data + 2 ) ) )
		{
			fputs( "AMP input did not contain one complete HCI ACL packet.\n", stderr );

			return ( FALSE );
		}

		return ( Save( path, data, actual ) );
	}

	if ( ( ! Legacy_Number( arg, 255, &count ) ) || ( ! *path ) )
	{
		return ( FALSE );
	}

	if ( ( ! strcmp( line, "wait" ) ) && ( count ) )
	{
		if ( ( session->PhysicalHandle ) && ( count >= AMP_PHYSICAL_COMPLETE ) && ( count <= AMP_PHYSICAL_DISCONNECTED ) )
		{
			fputs( "Use the managed AMP operations for physical link events.\n", stderr );

			return ( FALSE );
		}

		return ( ( NextEvent( session, count, 0, &event ) ) && ( Save( path, event.Bytes, event.Length ) ) );
	}

	if ( ! strcmp( line, "read-assoc" ) )
	{
		limit = LEGACY_LIMIT;

		if ( count )
		{
			arg = path;
			path = Argument( arg );

			if ( ( ! Legacy_Number( arg, LEGACY_LIMIT, &limit ) ) || ( ! limit ) || ( ! *path ) )
			{
				return ( FALSE );
			}
		}

		return ( ReadAssoc( session, count, limit, path, data ) );
	}

	if ( ( ! strcmp( line, "write-assoc" ) ) && ( count ) )
	{
		length = Load( path, data, session->MaxAssoc );

		return ( ( length ) && ( WriteAssoc( session, count, data, length ) ) );
	}

	if ( ( count ) && ( ( ! strcmp( line, "physical-create" ) ) || ( ! strcmp( line, "physical-accept" ) ) ) )
	{
		arg = path;
		path = Argument( arg );

		if ( ( ! *path ) || ( ! session->MaxAssoc ) || ( session->PhysicalHandle ) )
		{
			return ( FALSE );
		}

		length = Load( path, data, session->MaxAssoc );

		return ( StartPhysical( session, count, ! strcmp( line, "physical-accept" ), arg, data, length ) );
	}

	if ( ( ! strcmp( line, "physical-local" ) ) && ( count == session->PhysicalHandle ) && ( count ) )
	{
		arg = path;
		path = Argument( arg );

		if ( ( ! Legacy_Number( arg, LEGACY_LIMIT, &limit ) ) || ( ! limit ) || ( ! *path ) ||
			( ! NextEvent( session, AMP_CHANNEL_SELECTED, count, &event ) ) )
		{
			return ( FALSE );
		}

		return ( ReadAssoc( session, count, limit, path, data ) );
	}

	return ( FALSE );
}

// --

S32
Legacy_AMPSession( struct USB2_Register *reg, const struct LegacyTarget *target, const char *scriptPath )
{
	struct AMPSession session;
	FILE *script;

	U8 *data;
	char buffer[1024];
	char *line;
	char *end;
	U32 lineNumber;
	S32 success;

	if ( ( target->InputCount != 1 ) || ( target->OutputCount != 1 ) ||
		( target->Inputs[0] == target->InterruptIn ) )
	{
		fputs( "Expected one AMP bulk endpoint in each direction and a separate event endpoint.\n", stderr );

		return ( FALSE );
	}

	script = fopen( scriptPath, "r" );

	if ( ! script )
	{
		fprintf( stderr, "Could not open AMP session script %s.\n", scriptPath );

		return ( FALSE );
	}

	memset( &session, 0, sizeof( session ) );

	session.Registration = reg;
	session.Interface = target->Interface.IFC_Num;
	session.Credits = 1;
	session.WaitMS = AMP_WAIT_DEFAULT_MS;
	success = FALSE;

	data = malloc( AMP_ACL_SIZE );

	if ( ! data )
	{
		goto done;
	}

	session.Events = Legacy_InterruptInput( reg, target );
	session.Input = Legacy_BulkEndpoint( reg, session.Interface, target->Inputs[0] );
	session.Output = Legacy_BulkEndpoint( reg, session.Interface, target->Outputs[0] );

	if ( ( ! session.Events ) || ( ! session.Input ) || ( ! session.Output ) )
	{
		fputs( "Could not claim all AMP endpoints.\n", stderr );

		goto done;
	}

	if ( ! GetLimits( &session ) )
	{
		goto done;
	}

	lineNumber = 0;

	while ( fgets( buffer, sizeof( buffer ), script ) )
	{
		lineNumber++;

		if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) || ( ! Attached( &session ) ) )
		{
			goto done;
		}

		end = buffer + strlen( buffer );

		if ( ( end == buffer + sizeof( buffer ) - 1 ) && ( end[-1] != '\n' ) )
		{
			fprintf( stderr, "AMP script line %lu is too long.\n", (unsigned long) lineNumber );

			goto done;
		}

		while ( ( end > buffer ) && ( isspace( (unsigned char) end[-1] ) ) )
		{
			*--end = 0;
		}

		line = buffer;

		while ( isspace( (unsigned char) *line ) )
		{
			line++;
		}

		if ( ( *line ) && ( *line != '#' ) && ( ! Operation( &session, line, data ) ) )
		{
			fprintf( stderr, "AMP session failed at script line %lu.\n", (unsigned long) lineNumber );

			goto done;
		}
	}

	success = ! ferror( script );

done:
	if ( ( session.PhysicalHandle ) && ( Attached( &session ) ) )
	{
		// Give teardown its own bounded wait after a cancelled script.
		SetSignal( 0, SIGBREAKF_CTRL_C );

		session.WaitMS = AMP_WAIT_DEFAULT_MS;
		session.Closing = TRUE;

		DropScriptEvents( &session );

		if ( ! StopPhysical( &session ) )
		{
			fputs( "Could not confirm AMP physical link teardown. Reset the controller before retrying.\n", stderr );

			success = FALSE;
		}
	}

	if ( session.Detached )
	{
		success = FALSE;
	}

	if ( session.Output )
	{
		USB2_EPRes_Release( session.Output );
	}

	if ( session.Input )
	{
		USB2_EPRes_Release( session.Input );
	}

	if ( session.Events )
	{
		USB2_EPRes_Release( session.Events );
	}

	free( data );

	fclose( script );

	return ( success );
}

// --
