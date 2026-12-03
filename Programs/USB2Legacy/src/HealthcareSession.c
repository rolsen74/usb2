
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Healthcare.h"

#include <proto/dos.h>
#include <time.h>

// --

enum PHDCSessionResult
{
	PHDC_IO_NOT_SUBMITTED = -2,
	PHDC_SESSION_FAILED = -1,
	PHDC_SESSION_INVALID = 0,
	PHDC_SESSION_OK = 1
};

enum PHDCFraming
{
	PHDC_FRAME_SHORT,
	PHDC_FRAME_EXACT,
	PHDC_FRAME_ZLP
};

struct PHDCSessionPipe
{
	const struct PHDCEndpoint *Descriptor;
	struct USB2_EPResource *Resource;
	enum PHDCFraming Framing;
	U32 Limit;
	U8 Remaining;
};

struct PHDCSession
{
	struct USB2_Register *Reg;
	struct PHDCSessionPipe Pipes[30];
	U8 *Data;
	U32 Count;
	U32 Next;
	U16 Number;
	S32 Metadata;
	S32 Cancelled;
	S32 Detached;
};

// --

static S32
SessionAvailable( struct PHDCSession *session )
{
	struct USB2_NotifyMessage *message;

	while ( ( message = (PTR) GetMsg( session->Reg->Stack_MsgPort ) ) )
	{
		session->Detached |= message->nm_Command == USBNC_Detached;

		ReplyMsg( (PTR) message );
	}

	session->Cancelled |= ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) != 0;

	return ( ( ! session->Detached ) && ( ! session->Cancelled ) );
}

// --

static S32
SessionIO( struct PHDCSession *session, struct USB2_EPResource *resource )
{
	struct USB2_IORequest *io;

	U32 mask;
	U32 signals;
	S32 error;

	io = resource->IORequests[0];

	if ( ! SessionAvailable( session ) )
	{
		io->io_Data = NULL;

		return ( PHDC_IO_NOT_SUBMITTED );
	}

	mask = resource->MsgPortBit | session->Reg->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	SendIO( (PTR) io );

	while ( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( mask );
		session->Cancelled |= ( signals & SIGBREAKF_CTRL_C ) != 0;

		if ( ! SessionAvailable( session ) )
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
	session->Detached |= error == USB2Err_Device_Detached;

	return ( error ? -1 : (S32) io->io_Actual );
}

// --

static S32
SessionTransfer( struct PHDCSession *session, struct PHDCSessionPipe *pipe, U32 size, S32 zlp )
{
	struct USB2_IORequest *io;

	S32 read;
	S32 actual;

	read = ( pipe->Descriptor->Address & EPADR_Dir_In ) != 0;
	io = pipe->Resource->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = session->Data;
	io->io_Length = size;
	io->io_AllowShortPackets = read;
	io->io_AddZeroPackets = zlp;
	io->io_TimeOut = LEGACY_TIMEOUT;

	actual = SessionIO( session, pipe->Resource );

	if ( ( actual >= 0 ) && ( ( (U32) actual > size ) || ( ( ! read ) && ( (U32) actual != size ) ) ) )
	{
		return ( -1 );
	}

	return ( actual );
}

// --

static S32
SessionStatus( struct PHDCSession *session, U32 timeout )
{
	struct USB2_IORequest *io;

	U8 status[2];
	S32 actual;

	io = Legacy_PrepareControl( session->Reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		REQCODE_Get_Status, 0, session->Number, status, sizeof( status ), timeout );

	if ( ! io )
	{
		return ( -1 );
	}

	actual = SessionIO( session, session->Reg->Res_Control );

	return ( actual == sizeof( status ) ? ( status[0] | ( (U16) status[1] << 8 ) ) : -1 );
}

// --

static U64
SessionTime( void )
{
	struct timespec now;

	if ( clock_gettime( CLOCK_MONOTONIC, &now ) )
	{
		return ( 0 );
	}

	return ( (U64) now.tv_sec * 1000000ULL + (U64) now.tv_nsec / 1000ULL );
}

// --

static S32
SessionRecover( struct PHDCSession *session, struct PHDCSessionPipe *pipe )
{
	pipe->Remaining = 0;

	if ( session->Detached )
	{
		return ( FALSE );
	}

	if ( ! PHDC_ResetGroup( session->Reg, pipe->Descriptor, pipe->Resource, session->Data ) )
	{
		fputs( "PHDC: bulk recovery failed. Reconnect or reset the device before resuming.\n", stderr );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
SessionRead( struct PHDCSession *session, struct PHDCSessionPipe *pipe, const char *path )
{
	const struct PHDCEndpoint *descriptor;

	U32 address;
	U32 packet;
	U32 size;
	S32 actual;
	S32 bulk;
	S32 preamble;

	descriptor = pipe->Descriptor;
	address = descriptor->Address;
	packet = pipe->Resource->EndPointMax;
	bulk = descriptor->Type == EPATT_Type_Bulk;
	preamble = ( bulk ) && ( session->Metadata ) && ( ! pipe->Remaining );

	if ( ( preamble ) || ( ! bulk ) )
	{
		size = packet;
	}
	else
	{
		// Read past the limit to let a short packet or ZLP end the transfer.
		size = pipe->Limit + ( pipe->Framing == PHDC_FRAME_EXACT ? 0 : packet );
	}

	actual = SessionTransfer( session, pipe, size, FALSE );

	if ( actual == PHDC_IO_NOT_SUBMITTED )
	{
		return ( PHDC_SESSION_FAILED );
	}

	if ( ( actual < 0 ) ||
		( ( preamble ) && ( ! PHDC_ValidPreamble( descriptor, session->Data, actual, packet ) ) ) ||
		( ( bulk ) && ( ! preamble ) &&
		  ( ( (U32) actual > pipe->Limit ) ||
			( ( pipe->Framing != PHDC_FRAME_SHORT ) && ( (U32) actual != pipe->Limit ) ) ) ) )
	{
		if ( bulk )
		{
			SessionRecover( session, pipe );
		}
		else if ( pipe->Resource->IORequests[0]->io_Error == USB2Err_Host_Stall )
		{
			if ( ! USB2_EPRes_Destall( pipe->Resource ) )
			{
				fputs( "PHDC: could not clear the interrupt endpoint halt.\n", stderr );
			}
		}

		fprintf( stderr, "PHDC: endpoint 0x%02X receive or framing error.\n", (unsigned) address );

		return ( PHDC_SESSION_FAILED );
	}

	if ( preamble )
	{
		pipe->Remaining = session->Data[16];

		if ( ! PHDC_SaveFile( path, session->Data + PHDC_PREAMBLE_HEADER, session->Data[19] ) )
		{
			return ( PHDC_SESSION_FAILED );
		}

		printf( "metadata 0x%02X %u 0x%02X %u\n", (unsigned) address, (unsigned) pipe->Remaining,
			(unsigned) session->Data[18], (unsigned) session->Data[19] );
	}
	else
	{
		if ( pipe->Remaining )
		{
			pipe->Remaining--;
		}

		if ( ! PHDC_SaveFile( path, session->Data, actual ) )
		{
			return ( PHDC_SESSION_FAILED );
		}

		printf( "data 0x%02X %u\n", (unsigned) address, (unsigned) actual );
	}

	return ( PHDC_SESSION_OK );
}

// --

static S32
SessionNext( struct PHDCSession *session, const char *path )
{
	struct PHDCSessionPipe *pipe;

	U64 now;
	U64 deadline;
	U32 index;
	U32 scan;
	U8 address;
	S32 status;

	now = SessionTime();

	if ( ! now )
	{
		return ( PHDC_SESSION_FAILED );
	}

	deadline = now + LEGACY_TIMEOUT;

	while ( now < deadline )
	{
		if ( ! SessionAvailable( session ) )
		{
			return ( PHDC_SESSION_FAILED );
		}

		status = SessionStatus( session, deadline - now );

		if ( status < 0 )
		{
			fputs( "PHDC: Get Data Status failed.\n", stderr );

			return ( PHDC_SESSION_FAILED );
		}

		for ( scan = 0; scan < session->Count; scan++ )
		{
			index = ( session->Next + scan ) % session->Count;
			pipe = &session->Pipes[index];
			address = pipe->Descriptor->Address;

			if ( ( address & EPADR_Dir_In ) && ( status & ( 1U << EPADR_Dir_Number( address ) ) ) )
			{
				session->Next = ( index + 1 ) % session->Count;

				return ( SessionRead( session, pipe, path ) );
			}
		}

		Delay( 1 );

		now = SessionTime();

		if ( ! now )
		{
			return ( PHDC_SESSION_FAILED );
		}
	}

	puts( "idle" );

	return ( PHDC_SESSION_OK );
}

// --

static S32
SessionBegin( struct PHDCSession *session, struct PHDCSessionPipe *pipe, U32 count, U32 qos, const char *path )
{
	U32 packet;
	U32 limit;
	S32 opaque;
	S32 size;
	S32 actual;

	if ( ( ! session->Metadata ) || ( pipe->Remaining ) || ( ! count ) ||
		( ! PHDC_ValidQoS( pipe->Descriptor, qos ) ) )
	{
		return ( PHDC_SESSION_INVALID );
	}

	packet = pipe->Resource->EndPointMax;
	limit = packet - PHDC_PREAMBLE_HEADER - 1;

	if ( limit > 255 )
	{
		limit = 255;
	}

	opaque = strcmp( path, "-" ) ? PHDC_LoadFile( path, session->Data + PHDC_PREAMBLE_HEADER, limit ) : 0;

	if ( opaque < 0 )
	{
		return ( PHDC_SESSION_INVALID );
	}

	PHDC_BuildPreamble( session->Data, count, qos, opaque );

	size = PHDC_PREAMBLE_HEADER + opaque;

	actual = SessionTransfer( session, pipe, size, FALSE );

	if ( actual != size )
	{
		if ( actual != PHDC_IO_NOT_SUBMITTED )
		{
			SessionRecover( session, pipe );
		}

		return ( PHDC_SESSION_FAILED );
	}

	pipe->Remaining = count;

	puts( "ok" );

	return ( PHDC_SESSION_OK );
}

// --

static S32
SessionWrite( struct PHDCSession *session, struct PHDCSessionPipe *pipe, const char *path, S32 zlp )
{
	S32 size;
	S32 actual;

	if ( ( session->Metadata ) && ( ! pipe->Remaining ) )
	{
		return ( PHDC_SESSION_INVALID );
	}

	size = PHDC_LoadFile( path, session->Data, LEGACY_LIMIT );

	if ( size <= 0 )
	{
		return ( PHDC_SESSION_INVALID );
	}

	actual = SessionTransfer( session, pipe, size, zlp );

	if ( actual != size )
	{
		if ( actual != PHDC_IO_NOT_SUBMITTED )
		{
			SessionRecover( session, pipe );
		}

		return ( PHDC_SESSION_FAILED );
	}

	if ( pipe->Remaining )
	{
		pipe->Remaining--;
	}

	puts( "ok" );

	return ( PHDC_SESSION_OK );
}

// --

static char *
SessionWord( char **line )
{
	char *word;

	*line += strspn( *line, " \t" );
	word = *line;
	*line += strcspn( word, " \t" );

	if ( **line )
	{
		*(*line)++ = 0;
	}

	return ( word );
}

// --

static S32
SessionCommand( struct PHDCSession *session, const char *command, char *line )
{
	struct PHDCSessionPipe *pipe;

	const char *framing;
	const char *path;
	U32 address;
	U32 index;
	U32 count;
	U32 qos;
	U32 limit;

	if ( ! strcmp( command, "next" ) )
	{
		line += strspn( line, " \t" );

		return ( *line ? SessionNext( session, line ) : PHDC_SESSION_INVALID );
	}

	if ( ! Legacy_Number( SessionWord( &line ), 0x8f, &address ) )
	{
		return ( PHDC_SESSION_INVALID );
	}

	for ( index = 0; index < session->Count; index++ )
	{
		pipe = &session->Pipes[index];

		if ( pipe->Descriptor->Address == address )
		{
			break;
		}
	}

	if ( ( index == session->Count ) || ( pipe->Descriptor->Type != EPATT_Type_Bulk ) )
	{
		return ( PHDC_SESSION_INVALID );
	}

	if ( address & EPADR_Dir_In )
	{
		if ( strcmp( command, "frame" ) )
		{
			return ( PHDC_SESSION_INVALID );
		}

		framing = SessionWord( &line );

		if ( ( ! Legacy_Number( SessionWord( &line ), LEGACY_LIMIT, &limit ) ) || ( ! limit ) ||
			( *SessionWord( &line ) ) ||
			( ( strcmp( framing, "short" ) ) && ( strcmp( framing, "exact" ) ) && ( strcmp( framing, "zlp" ) ) ) )
		{
			return ( PHDC_SESSION_INVALID );
		}

		pipe->Limit = limit;
		pipe->Framing = ! strcmp( framing, "short" ) ? PHDC_FRAME_SHORT :
			! strcmp( framing, "exact" ) ? PHDC_FRAME_EXACT : PHDC_FRAME_ZLP;

		puts( "ok" );

		return ( PHDC_SESSION_OK );
	}

	if ( ! strcmp( command, "begin" ) )
	{
		if ( ( ! Legacy_Number( SessionWord( &line ), PHDC_MAX_GROUP, &count ) ) ||
			( ! Legacy_Number( SessionWord( &line ), PHDC_BULK_QOS, &qos ) ) )
		{
			return ( PHDC_SESSION_INVALID );
		}

		path = line + strspn( line, " \t" );

		return ( *path ? SessionBegin( session, pipe, count, qos, path ) : PHDC_SESSION_INVALID );
	}

	if ( ( ! strcmp( command, "write" ) ) || ( ! strcmp( command, "write-exact" ) ) )
	{
		path = line + strspn( line, " \t" );

		return ( *path ? SessionWrite( session, pipe, path, ! strcmp( command, "write" ) ) : PHDC_SESSION_INVALID );
	}

	return ( PHDC_SESSION_INVALID );
}

// --

static S32
SessionLine( struct PHDCSession *session, BPTR input, S32 interactive, char *line, U32 size )
{
	U32 used;
	S32 actual;

	if ( ! interactive )
	{
		if ( fgets( line, size, stdin ) )
		{
			return ( 1 );
		}

		return ( feof( stdin ) ? 0 : -1 );
	}

	used = 0;

	while ( used < size - 1 )
	{
		if ( ! SessionAvailable( session ) )
		{
			return ( -1 );
		}

		// Read only what the console handler reports available.
		if ( ! WaitForChar( input, 100000 ) )
		{
			if ( IoErr() )
			{
				return ( -1 );
			}

			continue;
		}

		actual = Read( input, line + used, 1 );

		if ( actual != 1 )
		{
			return ( ( ! actual ) && ( ! used ) ? 0 : -1 );
		}

		if ( line[used++] == '\n' )
		{
			break;
		}
	}

	line[used] = 0;

	return ( 1 );
}

// --

static S32
SessionRun( struct PHDCSession *session )
{
	char line[1024];
	char *arguments;
	char *end;
	const char *command;
	BPTR input;
	S32 interactive;
	S32 result;

	input = Input();

	interactive = IsInteractive( input );

	puts( "ready" );

	while ( fflush( stdout ) == 0 )
	{
		if ( ! SessionAvailable( session ) )
		{
			return ( FALSE );
		}

		result = SessionLine( session, input, interactive, line, sizeof( line ) );

		if ( ! SessionAvailable( session ) )
		{
			return ( FALSE );
		}

		if ( result <= 0 )
		{
			return ( result == 0 );
		}

		end = strchr( line, '\n' );

		if ( ! end )
		{
			fputs( "PHDC: incomplete or oversized session command.\n", stderr );

			puts( "error command-line" );
			fflush( stdout );

			return ( FALSE );
		}

		if ( ( end > line ) && ( end[-1] == '\r' ) )
		{
			end--;
		}

		*end = 0;
		arguments = line;
		command = SessionWord( &arguments );

		if ( ( ! strcmp( command, "quit" ) ) && ( ! *SessionWord( &arguments ) ) )
		{
			return ( TRUE );
		}

		result = SessionCommand( session, command, arguments );

		if ( result == PHDC_SESSION_FAILED )
		{
			puts( "error transport" );
			fflush( stdout );

			return ( FALSE );
		}

		if ( result == PHDC_SESSION_INVALID )
		{
			puts( "error command" );
		}
	}

	return ( FALSE );
}

// --

S32
PHDC_Session( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCInterface *interface, const char *mode )
{
	struct PHDCSession session;
	struct PHDCSessionPipe *pipe;
	const struct PHDCEndpoint *descriptor;
	struct MsgPort *port;

	U32 index;
	U32 maximum;
	S32 assume;
	S32 result;

	memset( &session, 0, sizeof( session ) );

	session.Reg = reg;
	session.Number = target->Interface.IFC_Num;
	session.Count = interface->Count;
	session.Metadata = ( ! strcmp( mode, "metadata" ) ) || ( ! strcmp( mode, "resume-metadata" ) );
	assume = ( ! strcmp( mode, "resume-raw" ) ) || ( ! strcmp( mode, "resume-metadata" ) );
	maximum = 1;
	result = FALSE;

	if ( ( ( ! session.Metadata ) && ( ! assume ) && ( strcmp( mode, "raw" ) ) ) ||
		( ( session.Metadata ) && ( ! interface->MetadataUsable ) ) )
	{
		return ( FALSE );
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( FALSE );
	}

	for ( index = 0; index < session.Count; index++ )
	{
		pipe = &session.Pipes[index];
		descriptor = &interface->Endpoints[index];
		pipe->Descriptor = descriptor;
		pipe->Limit = LEGACY_LIMIT;
		pipe->Framing = PHDC_FRAME_SHORT;

		pipe->Resource = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, session.Number,
			USB2Tag_EPRes_EndPointNr, descriptor->Address, USB2Tag_EPRes_EPType, descriptor->Type,
			USB2Tag_EPRes_MsgPort, port, TAG_END );

		if ( ( ! pipe->Resource ) || ( ! pipe->Resource->EndPointMax ) ||
			( ( session.Metadata ) && ( descriptor->Type == EPATT_Type_Bulk ) &&
			  ( pipe->Resource->EndPointMax <= PHDC_PREAMBLE_HEADER ) ) )
		{
			goto bailout;
		}

		if ( pipe->Resource->EndPointMax > maximum )
		{
			maximum = pipe->Resource->EndPointMax;
		}
	}

	session.Data = malloc( LEGACY_LIMIT + maximum );

	if ( ! session.Data )
	{
		goto bailout;
	}

	if ( ( ! assume ) && ( interface->Capabilities & PHDC_METADATA_CAPABILITY ) )
	{
		if ( ! PHDC_MetadataMode( reg, session.Number, session.Metadata ) )
		{
			fputs( "PHDC: could not establish the requested metadata mode.\n", stderr );

			goto bailout;
		}
	}

	result = SessionRun( &session );

bailout:
	for ( index = 0; index < session.Count; index++ )
	{
		pipe = &session.Pipes[index];

		if ( pipe->Resource )
		{
			if ( ( pipe->Remaining ) && ( ! SessionRecover( &session, pipe ) ) )
			{
				result = FALSE;
			}

			USB2_EPRes_Release( pipe->Resource );
		}
	}

	FreeSysObject( ASOT_PORT, port );

	free( session.Data );

	return ( result );
}

// --
