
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

	S32 attached;

	attached = TRUE;

	while ( ( message = (PTR) GetMsg( session->Registration->Stack_MsgPort ) ) )
	{
		if ( message->nm_Command == USBNC_Detached )
		{
			attached = FALSE;
		}

		ReplyMsg( (PTR) message );
	}

	return ( attached );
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

	return ( TRUE );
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

	if ( session->Count == AMP_EVENT_QUEUE )
	{
		fputs( "AMP event queue full. Read events before issuing more commands.\n", stderr );

		return ( FALSE );
	}

	session->Queued[session->Count++] = *event;

	return ( TRUE );
}

// --

static S32
NextEvent( struct AMPSession *session, U8 wanted, struct AMPEvent *event )
{
	U64 deadline;
	U32 idx;

	for ( idx = 0; idx < session->Count; idx++ )
	{
		if ( ( ! wanted ) || ( session->Queued[idx].Bytes[0] == wanted ) )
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

		if ( ( ! wanted ) || ( event->Bytes[0] == wanted ) )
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
WriteAssoc( struct AMPSession *session, U8 handle, const char *path, U8 *data )
{
	struct AMPEvent event;

	U8 command[8 + AMP_ASSOC_FRAGMENT];
	U32 size;
	U32 used;
	U32 remaining;
	U32 fragment;

	size = Load( path, data, session->MaxAssoc );

	if ( ! size )
	{
		return ( FALSE );
	}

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

		if ( ( ! length ) || ( ! Command( session, data, length, &event ) ) )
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
		return ( ( NextEvent( session, 0, &event ) ) && ( Save( path, event.Bytes, event.Length ) ) );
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
		return ( ( NextEvent( session, count, &event ) ) && ( Save( path, event.Bytes, event.Length ) ) );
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
		return ( WriteAssoc( session, count, path, data ) );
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
