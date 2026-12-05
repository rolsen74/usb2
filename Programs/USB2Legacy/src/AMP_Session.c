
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

// --

#define AMP_COMMAND_SIZE 258U
#define AMP_ACL_SIZE ( LEGACY_LIMIT + 4U )
#define AMP_ACL_COMPLETE 0x30
#define AMP_ASSOC_FRAGMENT 248U
#define AMP_EVENT_QUEUE 8U
#define AMP_READS 12U
#define AMP_WAIT_DEFAULT_MS 5120U
#define AMP_WAIT_MAX_MS 41000U
#define AMP_KEY_MAX 32U
#define AMP_PHYSICAL_COMPLETE 0x40
#define AMP_CHANNEL_SELECTED 0x41
#define AMP_PHYSICAL_DISCONNECTED 0x42
#define AMP_LOGICAL_COMPLETE 0x45
#define AMP_LOGICAL_DISCONNECTED 0x46
#define AMP_COMPLETED_BLOCKS 0x48
#define AMP_PHYSICAL_EVENTS 0x07
#define AMP_LOGICAL_EVENTS 0x60
#define AMP_BLOCK_EVENTS 0x01
#define AMP_LOGICAL_HANDLE_MAX 0x0eff
#define AMP_FLOW_SPEC_SIZE 16

struct AMPEvent
{
	U32 Length;
	U8 Bytes[AMP_EVENT_SIZE];
	S32 ManagedLogical;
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
	U16 LogicalHandle;
	U16 PendingOpcode;
	U8 Credits;
	U8 PhysicalHandle;
	U8 LogicalFlow;
	U8 EventMask[8];
	U8 UsedHandles[32];
	U8 CommandStatus;
	S32 CommandSent;
	S32 PhysicalCompleteSeen;
	S32 PhysicalReady;
	S32 PhysicalProvisional;
	S32 LogicalPending;
	S32 LogicalActive;
	S32 LogicalDisconnected;
	S32 LogicalStopSent;
	S32 ManagedLogical;
	S32 RawLogical;
	S32 RawACLSent;
	S32 PhysicalDisconnected;
	S32 PhysicalStopAccepted;
	S32 PendingPhysicalStop;
	S32 EventInterrupted;
	S32 EventDesynced;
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
	return ( Legacy_AMPAttached( session->Registration, &session->Detached ) );
}

// --

static S32
ReadEvent( struct AMPSession *session, struct AMPEvent *event, U64 deadline )
{
	S32 actual;

	actual = Legacy_AMPReadEvent( session->Registration, session->Events, event->Bytes, deadline,
		&session->Detached, &session->EventInterrupted, &session->EventDesynced );

	if ( actual < 0 )
	{
		return ( FALSE );
	}

	event->Length = actual;
	event->ManagedLogical = FALSE;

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
	else if ( ( session->LogicalPending ) && ( actual == 7 ) &&
		( event->Bytes[0] == AMP_LOGICAL_COMPLETE ) && ( event->Bytes[5] == session->PhysicalHandle ) &&
		( event->Bytes[6] == session->LogicalFlow ) )
	{
		event->ManagedLogical = TRUE;

		if ( ( ! event->Bytes[2] ) && ( Word( event->Bytes + 3 ) <= AMP_LOGICAL_HANDLE_MAX ) )
		{
			session->LogicalHandle = Word( event->Bytes + 3 );
			session->LogicalActive = TRUE;
		}
	}
	else if ( ( session->LogicalActive ) && ( actual == 6 ) &&
		( event->Bytes[0] == AMP_LOGICAL_DISCONNECTED ) &&
		( Word( event->Bytes + 3 ) == session->LogicalHandle ) )
	{
		event->ManagedLogical = TRUE;

		if ( ! event->Bytes[2] )
		{
			session->LogicalDisconnected = TRUE;
		}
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
MatchEvent( const struct AMPEvent *event, U8 wanted, U16 selector )
{
	if ( ! wanted )
	{
		return ( TRUE );
	}

	if ( event->Bytes[0] != wanted )
	{
		return ( FALSE );
	}

	if ( ! selector )
	{
		return ( TRUE );
	}

	switch ( wanted )
	{
		case AMP_CHANNEL_SELECTED: return ( ( event->Length == 3 ) && ( event->Bytes[2] == selector ) );
		case AMP_PHYSICAL_COMPLETE: return ( ( event->Length == 4 ) && ( event->Bytes[3] == selector ) );
		case AMP_PHYSICAL_DISCONNECTED: return ( ( event->Length == 5 ) && ( event->Bytes[3] == selector ) );
		case AMP_LOGICAL_COMPLETE:
		{
			return ( ( event->ManagedLogical ) && ( event->Bytes[5] == ( selector >> 8 ) ) &&
				( event->Bytes[6] == (U8) selector ) );
		}
		case AMP_LOGICAL_DISCONNECTED:
		{
			// A zero selector is a wildcard, while logical handle zero is valid.
			return ( ( event->ManagedLogical ) && ( Word( event->Bytes + 3 ) == selector - 1 ) );
		}
		default: return ( FALSE );
	}
}

// --

static S32
ManagedEvent( const struct AMPSession *session, const struct AMPEvent *event )
{
	U8 code;

	code = event->Bytes[0];

	if ( ( code == AMP_LOGICAL_COMPLETE ) || ( code == AMP_LOGICAL_DISCONNECTED ) )
	{
		return ( event->ManagedLogical );
	}

	return ( ( session->PhysicalHandle ) && ( code ) &&
		( MatchEvent( event, code, session->PhysicalHandle ) ) );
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
		( ! ManagedEvent( session, event ) ) )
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
NextEvent( struct AMPSession *session, U8 wanted, U16 selector, struct AMPEvent *event )
{
	U64 deadline;
	U32 idx;
	S32 logicalWait;

	logicalWait = ( selector ) && ( ( wanted == AMP_LOGICAL_COMPLETE ) || ( wanted == AMP_LOGICAL_DISCONNECTED ) );

	if ( ( logicalWait ) && ( session->PhysicalDisconnected ) )
	{
		return ( FALSE );
	}

	for ( idx = 0; idx < session->Count; idx++ )
	{
		if ( ( MatchEvent( session->Queued + idx, wanted, selector ) ) &&
			( ( selector ) || ( ! ManagedEvent( session, session->Queued + idx ) ) ) )
		{
			*event = session->Queued[idx];
			session->Count--;

			memmove( session->Queued + idx, session->Queued + idx + 1,
				( session->Count - idx ) * sizeof( *event ) );

			return ( TRUE );
		}
	}

	deadline = Legacy_AMPNow() + (U64) session->WaitMS * 1000U;

	for ( ;; )
	{
		if ( ! ReadEvent( session, event, deadline ) )
		{
			return ( FALSE );
		}

		if ( ( session->EventInterrupted ) || ( ( logicalWait ) && ( session->PhysicalDisconnected ) ) )
		{
			KeepEvent( session, event );

			return ( FALSE );
		}

		if ( ( MatchEvent( event, wanted, selector ) ) &&
			( ( selector ) || ( ! ManagedEvent( session, event ) ) ) )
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
FinishCommand( struct AMPSession *session, struct AMPEvent *event )
{
	const U8 *bytes;

	U64 deadline;
	U32 tries;
	U16 opcode;

	if ( session->EventDesynced )
	{
		return ( FALSE );
	}

	opcode = session->PendingOpcode;

	if ( ! opcode )
	{
		return ( TRUE );
	}

	deadline = Legacy_AMPNow() + LEGACY_TIMEOUT;

	for ( tries = 0; tries < AMP_READS; tries++ )
	{
		if ( ! ReadEvent( session, event, deadline ) )
		{
			return ( FALSE );
		}

		bytes = event->Bytes;

		if ( ( bytes[0] == 0x0e ) && ( Word( bytes + 3 ) == opcode ) && ( event->Length >= 6 ) )
		{
			session->CommandStatus = bytes[5];
		}
		else if ( ( bytes[0] == 0x0f ) && ( Word( bytes + 4 ) == opcode ) )
		{
			session->CommandStatus = bytes[2];
		}
		else if ( ( KeepEvent( session, event ) ) && ( ! session->EventInterrupted ) )
		{
			continue;
		}
		else
		{
			return ( FALSE );
		}

		session->PendingOpcode = 0;

		if ( session->PendingPhysicalStop )
		{
			session->PhysicalStopAccepted = ( bytes[0] == 0x0f ) && ( ! session->CommandStatus );
			session->PhysicalDisconnected |= session->CommandStatus == 0x02;
		}

		return ( ! session->EventInterrupted );
	}

	fputs( "No matching AMP HCI command response.\n", stderr );

	return ( FALSE );
}

// --

static S32
Command( struct AMPSession *session, U8 *command, U32 length, struct AMPEvent *event )
{
	struct USB2_IORequest *io;

	U64 deadline;
	U32 tries;
	U16 opcode;
	S32 error;

	session->CommandSent = FALSE;
	session->CommandStatus = 0;

	if ( ( length < 3 ) || ( length != 3U + command[2] ) )
	{
		fputs( "Invalid AMP HCI command length.\n", stderr );

		return ( FALSE );
	}

	opcode = Word( command );

	if ( ( ! opcode ) || ( ! FinishCommand( session, event ) ) )
	{
		return ( FALSE );
	}

	session->CommandStatus = 0;
	deadline = Legacy_AMPNow() + LEGACY_TIMEOUT;

	for ( tries = 0; ( ! session->Credits ) && ( tries < AMP_READS ); tries++ )
	{
		if ( ( ! ReadEvent( session, event, deadline ) ) || ( ! KeepEvent( session, event ) ) ||
			( session->EventInterrupted ) )
		{
			return ( FALSE );
		}
	}

	if ( ! session->Credits )
	{
		fputs( "The AMP controller has no HCI command credits.\n", stderr );

		return ( FALSE );
	}

	if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) || ( ! Attached( session ) ) )
	{
		return ( FALSE );
	}

	io = Legacy_PrepareControl( session->Registration, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x2b, 0, session->Interface, command, length, LEGACY_TIMEOUT );

	if ( ! io )
	{
		return ( FALSE );
	}

	// Once submitted, a failed transfer may still have reached the controller.
	session->CommandSent = TRUE;
	session->PendingOpcode = opcode;
	session->PendingPhysicalStop = ( opcode == 0x0437 ) && ( length == 5 ) &&
		( session->PhysicalHandle ) && ( command[3] == session->PhysicalHandle );
	session->Credits--;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( session->Registration->Res_Control );
	}

	if ( ( error ) || ( io->io_Actual != length ) )
	{
		fputs( "AMP HCI command transfer failed.\n", stderr );

		return ( FALSE );
	}

	if ( ! FinishCommand( session, event ) )
	{
		return ( FALSE );
	}

	if ( session->CommandStatus )
	{
		fprintf( stderr, "AMP HCI command $%04X failed (status $%02X).\n",
			(unsigned) opcode, (unsigned) session->CommandStatus );

		return ( FALSE );
	}

	return ( TRUE );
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
ReleaseLogical( struct AMPSession *session )
{
	U32 read;
	U32 keep;

	keep = 0;

	for ( read = 0; read < session->Count; read++ )
	{
		if ( session->Queued[read].ManagedLogical )
		{
			continue;
		}

		session->Queued[keep++] = session->Queued[read];
	}

	session->Count = keep;
	session->LogicalPending = FALSE;
	session->LogicalActive = FALSE;
	session->LogicalDisconnected = FALSE;
	session->LogicalStopSent = FALSE;
}

// --

static S32
StopLogical( struct AMPSession *session )
{
	struct AMPEvent event;

	U8 command[5];
	U16 handle;
	S32 accepted;

	handle = session->LogicalHandle;

	if ( ( ! session->LogicalDisconnected ) && ( ! session->PhysicalDisconnected ) )
	{
		if ( session->LogicalStopSent )
		{
			return ( FALSE );
		}

		command[0] = 0x3a;
		command[1] = 0x04;
		command[2] = 2;
		command[3] = handle;
		command[4] = handle >> 8;

		accepted = Command( session, command, sizeof( command ), &event );

		session->LogicalStopSent = ( session->CommandSent ) && ( ! session->CommandStatus );

		if ( ! accepted )
		{
			if ( session->CommandStatus != 0x02 )
			{
				return ( FALSE );
			}
		}
		else if ( ( event.Bytes[0] != 0x0f ) ||
			( ( ! session->LogicalDisconnected ) &&
			  ( ( ! NextEvent( session, AMP_LOGICAL_DISCONNECTED, handle + 1, &event ) ) || ( event.Bytes[2] ) ) ) )
		{
			return ( FALSE );
		}
	}

	ReleaseLogical( session );

	return ( TRUE );
}

// --

static S32
StartLogical( struct AMPSession *session, S32 accept, const char *flows )
{
	struct AMPEvent event;

	U8 command[4 + AMP_FLOW_SPEC_SIZE * 2];
	U8 mask[11];

	if ( ( ! session->PhysicalReady ) || ( session->PhysicalDisconnected ) ||
		( session->LogicalPending ) || ( ( session->LogicalActive ) && ( ! session->LogicalDisconnected ) ) ||
		( session->RawLogical ) )
	{
		fputs( "A connected managed physical link with no active logical link is required.\n", stderr );

		return ( FALSE );
	}

	if ( Load( flows, command + 4, sizeof( command ) - 4 ) != sizeof( command ) - 4 )
	{
		fputs( "Expected a 32-byte file with transmit and receive AMP flow specifications.\n", stderr );

		return ( FALSE );
	}

	ReleaseLogical( session );

	if ( ! session->ManagedLogical )
	{
		memcpy( mask + 3, session->EventMask, sizeof( session->EventMask ) );

		mask[0] = 0x63;
		mask[1] = 0x0c;
		mask[2] = 8;
		mask[3] |= AMP_PHYSICAL_EVENTS | AMP_LOGICAL_EVENTS;
		mask[4] |= AMP_BLOCK_EVENTS;

		if ( ( ! Command( session, mask, sizeof( mask ), &event ) ) || ( event.Bytes[0] != 0x0e ) )
		{
			return ( FALSE );
		}

		memcpy( session->EventMask, mask + 3, sizeof( session->EventMask ) );

		session->ManagedLogical = TRUE;
	}

	if ( session->PhysicalDisconnected )
	{
		return ( FALSE );
	}

	command[0] = accept ? 0x39 : 0x38;
	command[1] = 0x04;
	command[2] = sizeof( command ) - 3;
	command[3] = session->PhysicalHandle;
	session->LogicalFlow = command[4];
	session->LogicalPending = TRUE;

	if ( ! Command( session, command, sizeof( command ), &event ) )
	{
		if ( ( ! session->CommandSent ) || ( session->CommandStatus ) )
		{
			session->LogicalPending = FALSE;
		}

		return ( FALSE );
	}

	if ( ( event.Bytes[0] != 0x0f ) ||
		( ! NextEvent( session, AMP_LOGICAL_COMPLETE,
			( (U16) session->PhysicalHandle << 8 ) | session->LogicalFlow, &event ) ) )
	{
		return ( FALSE );
	}

	if ( event.Bytes[2] )
	{
		fprintf( stderr, "AMP logical link failed (HCI status $%02X).\n", (unsigned) event.Bytes[2] );

		return ( FALSE );
	}

	if ( ( ! session->LogicalActive ) || ( session->PhysicalDisconnected ) || ( session->LogicalDisconnected ) )
	{
		fputs( "The AMP logical completion did not establish a usable link.\n", stderr );

		return ( FALSE );
	}

	session->LogicalPending = FALSE;

	printf( "AMP logical handle $%04X connected.\n", (unsigned) session->LogicalHandle );

	return ( TRUE );
}

// --

static S32
CompletedBlocks( const struct AMPEvent *event, U16 handle, U32 expected )
{
	const U8 *bytes;

	U32 offset;
	U32 packets;
	U32 blocks;

	bytes = event->Bytes;

	if ( ( event->Length < 5 ) || ( event->Length != 5U + 6U * bytes[4] ) )
	{
		return ( -1 );
	}

	packets = 0;
	blocks = 0;

	for ( offset = 5; offset < event->Length; offset += 6 )
	{
		if ( Word( bytes + offset ) == handle )
		{
			packets += Word( bytes + offset + 2 );
			blocks += Word( bytes + offset + 4 );
		}
	}

	if ( ( ! packets ) && ( ! blocks ) )
	{
		return ( 0 );
	}

	return ( ( ( packets == 1 ) && ( blocks == expected ) ) ? 1 : -1 );
}

// --

static S32
SendLogical( struct AMPSession *session, U8 *data, U32 length )
{
	struct AMPEvent event;

	U8 mode[3];
	U8 limits[3];
	U64 deadline;
	U32 payload;
	U32 blockSize;
	U32 blocks;
	S32 completed;

	mode[0] = 0x66;
	mode[1] = 0x0c;
	mode[2] = 0;
	limits[0] = 0x0a;
	limits[1] = 0x10;
	limits[2] = 0;

	if ( ( length <= 4 ) || ( ( data[1] & 0xf0 ) != AMP_ACL_COMPLETE ) )
	{
		fputs( "Managed AMP ACL requires a complete point-to-point PDU.\n", stderr );

		return ( FALSE );
	}

	if ( ( ! session->LogicalActive ) || ( session->LogicalDisconnected ) || ( session->PhysicalDisconnected ) )
	{
		fputs( "No connected managed AMP logical link.\n", stderr );

		return ( FALSE );
	}

	if ( session->RawACLSent )
	{
		fputs( "Managed ACL sends require a session without previous raw ACL sends.\n", stderr );

		return ( FALSE );
	}

	if ( ( ! Command( session, mode, sizeof( mode ), &event ) ) || ( event.Bytes[0] != 0x0e ) ||
		( event.Length != 7 ) || ( event.Bytes[6] != 1 ) ||
		( ! Command( session, limits, sizeof( limits ), &event ) ) || ( event.Bytes[0] != 0x0e ) ||
		( event.Length != 12 ) || ( session->LogicalDisconnected ) || ( session->PhysicalDisconnected ) )
	{
		fputs( "Could not read the AMP controller's data-block flow control limits.\n", stderr );

		return ( FALSE );
	}

	payload = length - 4;
	blockSize = Word( event.Bytes + 8 );

	if ( ( ! blockSize ) || ( payload > Word( event.Bytes + 6 ) ) )
	{
		fputs( "AMP ACL payload exceeds the controller limits or block size is invalid.\n", stderr );

		return ( FALSE );
	}

	blocks = ( payload + blockSize - 1 ) / blockSize;

	if ( blocks > Word( event.Bytes + 10 ) )
	{
		fputs( "The AMP controller has too few data blocks for this ACL frame.\n", stderr );

		return ( FALSE );
	}

	data[0] = session->LogicalHandle;
	data[1] = ( data[1] & 0xf0 ) | ( session->LogicalHandle >> 8 );

	if ( Legacy_BulkTransfer( session->Output, data, length, FALSE ) != (S32) length )
	{
		return ( FALSE );
	}

	deadline = Legacy_AMPNow() + (U64) session->WaitMS * 1000U;

	// One managed frame may be outstanding. Refresh the block pool size before the next send.
	for ( ;; )
	{
		if ( ( ! ReadEvent( session, &event, deadline ) ) || ( session->EventInterrupted ) )
		{
			return ( FALSE );
		}

		if ( event.Bytes[0] == AMP_COMPLETED_BLOCKS )
		{
			completed = CompletedBlocks( &event, session->LogicalHandle, blocks );

			if ( completed )
			{
				if ( completed < 0 )
				{
					fputs( "Invalid AMP data-block completion.\n", stderr );
				}

				return ( completed > 0 );
			}
		}

		if ( ( ! KeepEvent( session, &event ) ) || ( session->LogicalDisconnected ) || ( session->PhysicalDisconnected ) )
		{
			return ( FALSE );
		}
	}
}

// --

static S32
ReceiveACL( struct AMPSession *session, U8 *data, U32 capacity )
{
	U64 now;
	U64 deadline;
	U32 packet;
	U32 used;
	U32 expected;
	U32 length;
	S32 actual;

	packet = session->Input->EndPointMax;
	used = 0;
	expected = 0;
	deadline = Legacy_AMPNow() + LEGACY_TIMEOUT;

	if ( ! packet )
	{
		return ( -1 );
	}

	for ( ;; )
	{
		now = Legacy_AMPNow();

		if ( ( ! now ) || ( now >= deadline ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) || ( ! Attached( session ) ) )
		{
			return ( -1 );
		}

		length = MIN( packet, capacity - used );

		actual = Legacy_BulkTransferTimeout( session->Input, data + used, length, TRUE, deadline - now );

		// A ZLP after the preceding frame may be waiting on the endpoint.
		if ( ( ! actual ) && ( ! used ) )
		{
			continue;
		}

		if ( ( actual <= 0 ) || ( (U32) actual > length ) )
		{
			return ( -1 );
		}

		used += actual;

		if ( ( ! expected ) && ( used >= 4 ) )
		{
			expected = 4U + Word( data + 2 );

			if ( expected > capacity )
			{
				return ( -1 );
			}
		}

		if ( ( expected ) && ( used >= expected ) )
		{
			return ( ( used == expected ) ? (S32) used : -1 );
		}
		if ( ( (U32) actual != packet ) || ( used == capacity ) )
		{
			return ( -1 );
		}
	}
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
		if ( ManagedEvent( session, session->Queued + read ) )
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
		if ( ! ManagedEvent( session, session->Queued + read ) )
		{
			session->Queued[keep++] = session->Queued[read];
		}
	}

	session->Count = keep;
	ReleaseLogical( session );

	session->PhysicalHandle = 0;
	session->PhysicalCompleteSeen = FALSE;
	session->PhysicalReady = FALSE;
	session->PhysicalProvisional = FALSE;
	session->ManagedLogical = FALSE;
	session->RawLogical = FALSE;
	session->PhysicalDisconnected = FALSE;
	session->PhysicalStopAccepted = FALSE;
}

// --

static S32
StopPhysical( struct AMPSession *session )
{
	struct AMPEvent event;

	U8 command[5];
	U8 handle;

	if ( ! FinishCommand( session, &event ) )
	{
		return ( FALSE );
	}

	if ( session->PhysicalProvisional )
	{
		if ( session->CommandStatus )
		{
			ReleasePhysical( session );

			return ( TRUE );
		}

		session->PhysicalProvisional = FALSE;
	}

	if ( ( session->LogicalActive ) && ( ! session->PhysicalStopAccepted ) )
	{
		// Physical teardown also removes any remaining logical links.
		StopLogical( session );

		if ( ! FinishCommand( session, &event ) )
		{
			return ( FALSE );
		}
	}

	handle = session->PhysicalHandle;

	if ( ( ! session->PhysicalDisconnected ) && ( ! session->PhysicalStopAccepted ) )
	{
		command[0] = 0x37;
		command[1] = 0x04;
		command[2] = 2;
		command[3] = handle;
		command[4] = 0x13;

		if ( ( ! Command( session, command, sizeof( command ), &event ) ) && ( ! session->PhysicalDisconnected ) )
		{
			if ( ( ! session->Closing ) || ( ! session->PendingOpcode ) || ( ! FinishCommand( session, &event ) ) )
			{
				return ( FALSE );
			}
		}
	}

	if ( ! session->PhysicalDisconnected )
	{
		if ( ( ! session->PhysicalStopAccepted ) ||
			( ! NextEvent( session, AMP_PHYSICAL_DISCONNECTED, handle, &event ) ) || ( event.Bytes[2] ) )
		{
			return ( FALSE );
		}
	}

	// Cancelling an unfinished setup yields a completion after disconnection.
	if ( ( session->PhysicalStopAccepted ) && ( ! session->PhysicalCompleteSeen ) &&
		( ( ! NextEvent( session, AMP_PHYSICAL_COMPLETE, handle, &event ) ) || ( event.Bytes[2] != 0x02 ) ) )
	{
		return ( FALSE );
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
	mask[3] = AMP_PHYSICAL_EVENTS;

	if ( ( ! Command( session, mask, sizeof( mask ), &event ) ) || ( event.Bytes[0] != 0x0e ) )
	{
		fputs( "Could not enable HCI physical link events.\n", stderr );

		return ( FALSE );
	}

	memcpy( session->EventMask, mask + 3, sizeof( session->EventMask ) );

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
			session->PhysicalProvisional = session->PendingOpcode != 0;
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
	U16 opcode;
	U8 eventMask;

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

			session->PhysicalReady = TRUE;

			printf( "AMP physical handle $%02X connected.\n", (unsigned) session->PhysicalHandle );

			return ( TRUE );
		}

		if ( ! strcmp( line, "physical-stop" ) )
		{
			return ( StopPhysical( session ) );
		}

		if ( ( ! strcmp( line, "logical-stop" ) ) && ( session->LogicalActive ) )
		{
			return ( StopLogical( session ) );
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

	if ( ( ! strcmp( line, "logical-create" ) ) || ( ! strcmp( line, "logical-accept" ) ) )
	{
		return ( StartLogical( session, ! strcmp( line, "logical-accept" ), path ) );
	}

	if ( ! strcmp( line, "command" ) )
	{
		length = Load( path, data, AMP_COMMAND_SIZE );

		if ( length < 3 )
		{
			return ( FALSE );
		}

		opcode = Word( data );
		eventMask = AMP_PHYSICAL_EVENTS | ( session->ManagedLogical ? AMP_LOGICAL_EVENTS : 0 );

		if ( ( session->PhysicalHandle ) && ( ( opcode == 0x0c03 ) ||
			( ( opcode == 0x0c63 ) && ( ( length != 11 ) || ( ( data[3] & eventMask ) != eventMask ) ||
			  ( ( session->ManagedLogical ) && ( ! ( data[4] & AMP_BLOCK_EVENTS ) ) ) ) ) ||
			( ( session->ManagedLogical ) && ( opcode == 0x0c67 ) ) ) )
		{
			fputs( "Stop the managed AMP link before changing its controller state.\n", stderr );

			return ( FALSE );
		}

		if ( ( session->PhysicalHandle ) && ( opcode >= 0x0438 ) && ( opcode <= 0x043c ) )
		{
			if ( session->ManagedLogical )
			{
				fputs( "Use the managed AMP operations for logical link control.\n", stderr );

				return ( FALSE );
			}

			session->RawLogical = TRUE;
		}

		if ( ! Command( session, data, length, &event ) )
		{
			return ( FALSE );
		}

		if ( ( session->PhysicalHandle ) && ( opcode == 0x0c63 ) && ( event.Bytes[0] == 0x0e ) )
		{
			memcpy( session->EventMask, data + 3, sizeof( session->EventMask ) );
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

	if ( ( ! strcmp( line, "send" ) ) || ( ! strcmp( line, "logical-send" ) ) )
	{
		length = Load( path, data, AMP_ACL_SIZE );

		if ( ( length < 4 ) || ( length != 4U + Word( data + 2 ) ) )
		{
			fputs( "Expected one complete HCI ACL packet in the AMP input file.\n", stderr );

			return ( FALSE );
		}

		if ( ! strcmp( line, "logical-send" ) )
		{
			return ( SendLogical( session, data, length ) );
		}

		if ( session->ManagedLogical )
		{
			fputs( "Use logical-send for data on the managed AMP link.\n", stderr );

			return ( FALSE );
		}

		session->RawACLSent = TRUE;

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

		actual = ReceiveACL( session, data, count );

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
	struct AMPEvent event;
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
	if ( ( ( session.PhysicalHandle ) || ( session.PendingOpcode ) || ( session.EventDesynced ) ) && ( Attached( &session ) ) )
	{
		// Give teardown its own bounded wait after a cancelled script.
		SetSignal( 0, SIGBREAKF_CTRL_C );

		session.WaitMS = AMP_WAIT_DEFAULT_MS;
		session.Closing = TRUE;

		DropScriptEvents( &session );

		if ( session.PhysicalHandle ? ! StopPhysical( &session ) : ! FinishCommand( &session, &event ) )
		{
			fputs( "Could not confirm AMP command retirement or link teardown. Reset the controller before retrying.\n", stderr );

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
