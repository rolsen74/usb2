
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TypeCBridge.h"
#include <devices/timer.h>

// --

#define PPM_COMMAND_ONLY 0x0001U
#define PPM_WATCH_NOTIFICATIONS 0xd8e5U
#define PPM_ACK_CHANGE 1U
#define PPM_ACK_COMMAND 2U
#define PPM_WATCH_DEFAULT_SECONDS 30U
#define PPM_QUERY_SECONDS 10U
#define PPM_CHANGE_PROVIDER ( 1U << 5 )
#define PPM_CHANGE_ERROR ( 1U << 15 )
#define PPM_WATCH_MAX_SECONDS 120U
#define PPM_WATCH_MAX_EVENTS 64U
#define PPM_RECOVER_SECONDS 2U
#define PPM_RESTORE_SECONDS 4U
#define BRIDGE_ENABLE_BILLBOARD 0x04
#define BRIDGE_NOTIFY_BILLBOARD 0x03

enum WatchPhase
{
	WATCH_IDLE,
	WATCH_COMMAND_REPLY,
	WATCH_COMMAND_RECEIVED,
	WATCH_ACK_REPLY,
	WATCH_CHANGE_ACK_REPLY,
	WATCH_CANCEL_REPLY,
	WATCH_RESET_REPLY,
	WATCH_UNCONFIRMED
};

struct BridgeWatch
{
	struct USB2_Register *Registration;
	struct USB2_EPResource *Input;
	struct TimeRequest *Timer;
	enum WatchPhase Phase;
	U32 Connectors;
	U16 Number;
	U8 Pending;
	U8 NextPending;
	U32 ErrorEvents;
	U32 HandledErrors;
	U32 CommandErrors;
	U8 Command;
	U8 Expected;
	U32 BillboardEvents;
	S32 Billboard;
	S32 Detached;
	S32 Cleanup;
	S32 EnableAttempted;
	S32 Cancelled;
	S32 Halted;
};

// --

static S32
Available( struct BridgeWatch *watch )
{
	struct USB2_NotifyMessage *message;

	while( ( message = (PTR) GetMsg( watch->Registration->Stack_MsgPort ) ) )
	{
		watch->Detached |= ( message->nm_Command == USBNC_Detached );

		ReplyMsg( (PTR) message );
	}

	return ( ! watch->Detached );
}

// --

static S32
KeepWaiting( struct BridgeWatch *watch )
{
	if ( ! watch->Cleanup )
	{
		watch->Cancelled |= ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) != 0;
	}

	return ( ( Available( watch ) ) && ( ! CheckIO( &watch->Timer->Request ) ) &&
		( ( watch->Cleanup ) || ( ! watch->Cancelled ) ) );
}

// --

static S32
WatchIO( struct BridgeWatch *watch, struct USB2_EPResource *resource, enum WatchPhase phase, S32 enabling )
{
	struct USB2_IORequest *io;

	U32 mask;
	U32 signals;
	S32 error;

	io = resource->IORequests[0];
	mask = resource->MsgPortBit | watch->Registration->Stack_MsgPortBit |
		( 1UL << watch->Timer->Request.io_Message.mn_ReplyPort->mp_SigBit );

	if ( ! KeepWaiting( watch ) )
	{
		return ( FALSE );
	}

	if ( ! watch->Cleanup )
	{
		mask |= SIGBREAKF_CTRL_C;
	}

	watch->Phase = phase;
	watch->EnableAttempted |= enabling;

	SendIO( (PTR) io );

	while( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( mask );

		watch->Cancelled |= ( signals & SIGBREAKF_CTRL_C ) != 0;

		if ( ! KeepWaiting( watch ) )
		{
			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	watch->Detached |= error == USB2Err_Device_Detached;
	watch->Halted |= ( resource == watch->Input ) && ( error == USB2Err_Host_Stall );

	// Decode completed I/O even when timeout or Ctrl+C won the same wait.
	KeepWaiting( watch );

	return ( ! error );
}

// --

static S32
WatchControl( struct BridgeWatch *watch, U8 type, U8 request, U16 value, U16 index,
	U8 *data, U16 length, enum WatchPhase phase, S32 enabling )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 success;

	resource = watch->Registration->Res_Control;
	io = resource->IORequests[0];
	setup = resource->SetupData;

	setup->RequestType = type;
	setup->RequestCode = request;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_Command = ( type & REQTYPE_Read ) ? CMD_READ : CMD_WRITE;
	io->io_Length = length;
	io->io_Data = data;
	io->io_TimeOut = 0;
	io->io_Error = 0;
	io->io_AllowShortPackets = FALSE;

	success = WatchIO( watch, resource, phase, enabling );

	io->io_Data = NULL;

	if ( ( request == BRIDGE_SEND_PPM ) && ( type == ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface ) ) &&
		( io->io_Error == USB2Err_Host_Stall ) && ( watch->Phase == phase ) )
	{
		// A refused USB request does not start the new PPM transaction.
		watch->Phase = WATCH_UNCONFIRMED;
	}


	return ( ( success ) && ( io->io_Actual == length ) );
}

// --

static S32
WatchSend( struct BridgeWatch *watch, U8 code, U32 parameter, enum WatchPhase phase )
{
	U8 command[8];

	memset( command, 0, sizeof( command ) );

	command[0] = code;
	command[2] = parameter;
	command[3] = parameter >> 8;
	command[4] = parameter >> 16;
	command[5] = parameter >> 24;

	return ( WatchControl( watch, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		BRIDGE_SEND_PPM, 0, watch->Number, command, sizeof( command ), phase,
		( code == PPM_ENABLE ) && ( parameter == PPM_WATCH_NOTIFICATIONS ) ) );
}

// --

static S32
ValidCCI( U8 status, U8 connector, U8 length )
{
	switch ( status )
	{
		case 0:
			return ( ! length );

		case PPM_ERROR:
			return ( ! length );

		case PPM_ACKNOWLEDGED:
			// A coalesced connector indicator is handled as a separate event.
			return ( ! length );

		case PPM_RESET_COMPLETED:
			return ( ( ! connector ) && ( ! length ) );

		case PPM_COMPLETED:
			return ( TRUE );

		case PPM_COMPLETED | PPM_NOT_SUPPORTED:
		case PPM_COMPLETED | PPM_ERROR:
		case PPM_COMPLETED | PPM_CANCELLED:
			return ( ! length );

		default:
			return ( FALSE );
	}
}

// --

static S32 BillboardChange( struct BridgeWatch *watch );

// --

static S32
WatchRead( struct BridgeWatch *watch, U8 wanted, U8 *reply )
{
	struct USB2_IORequest *io;

	U8 connector;
	U8 status;
	S32 success;
	S32 retried;

	retried = FALSE;
	io = watch->Input->IORequests[0];

	for ( ;; )
	{
		io->io_Command = CMD_READ;
		io->io_Data = reply;
		io->io_Length = 64;
		io->io_TimeOut = 0;
		io->io_AllowShortPackets = TRUE;

		success = WatchIO( watch, watch->Input, watch->Phase, FALSE );

		io->io_Data = NULL;

		if ( ( ! success ) && ( watch->Halted ) && ( ! retried ) && ( KeepWaiting( watch ) ) &&
			( USB2_EPRes_Destall( watch->Input ) ) )
		{
			retried = TRUE;
			watch->Halted = FALSE;

			continue;
		}

		if ( ! success )
		{
			return ( FALSE );
		}

		if ( ( io->io_Actual < 4 ) || ( io->io_Actual > 64 ) )
		{
			return ( FALSE );
		}

		if ( reply[0] == BRIDGE_NOTIFY_BILLBOARD )
		{
			if ( ( io->io_Actual != 4 ) || ( reply[1] | reply[2] | reply[3] ) || ( ! BillboardChange( watch ) ) )
			{
				return ( FALSE );
			}

			watch->BillboardEvents++;

			if ( ( watch->Billboard ) && ( ! wanted ) )
			{
				return ( TRUE );
			}

			continue;
		}

		if ( reply[0] != BRIDGE_NOTIFY_PPM )
		{
			fputs( "Unhandled Type-C Bridge notification. Check for another Bridge policy owner.\n", stderr );

			return ( FALSE );
		}

		if ( ( io->io_Actual < 8 ) || ( reply[1] | reply[2] | reply[3] ) || ( reply[5] != io->io_Actual - 8 ) )
		{
			return ( FALSE );
		}

		status = reply[7] & ~( PPM_BUSY | 1U );
		connector = reply[4] >> 1;

		if ( ( wanted == PPM_RESET_COMPLETED ) && ( status != wanted ) )
		{
			// Reset supersedes earlier replies and events, which must not be acknowledged.
			continue;
		}

		if ( ( ! ValidCCI( status, connector, reply[5] ) ) ||
			( ( connector ) && ( ( connector >= 16 ) || ( ! ( watch->Connectors & ( 1U << connector ) ) ) ) ) )
		{
			fputs( "Invalid Type-C Bridge PPM notification.\n", stderr );

			return ( FALSE );
		}

		if ( connector )
		{
			U8 *pending;

			pending = ( watch->Phase == WATCH_CHANGE_ACK_REPLY ) ? &watch->NextPending : &watch->Pending;

			if ( ( *pending ) && ( *pending != connector ) )
			{
				fputs( "Type-C Bridge reported two unacknowledged connectors.\n", stderr );

				return ( FALSE );
			}

			*pending = connector;
		}

		if ( status == PPM_ERROR )
		{
			watch->ErrorEvents++;
		}

		reply[7] = status;

		if ( ! wanted )
		{
			if ( ( status & PPM_COMPLETED ) || ( status == PPM_RESET_COMPLETED ) || ( status == PPM_ACKNOWLEDGED ) )
			{
				watch->Phase = WATCH_UNCONFIRMED;

				fputs( "Unexpected PPM completion while waiting for a connector event. Use bridge reset to recover.\n", stderr );

				return ( FALSE );
			}

			if ( ( watch->Pending ) || ( watch->ErrorEvents != watch->HandledErrors ) )
			{
				return ( TRUE );
			}
		}
		else if ( wanted == PPM_COMPLETED )
		{
			if ( ( status & PPM_COMPLETED ) && ( ! ( status & PPM_CANCELLED ) ) )
			{
				return ( TRUE );
			}
		}
		else if ( status == wanted )
		{
			return ( TRUE );
		}
	}
}

// --

static S32
ReadAck( struct BridgeWatch *watch )
{
	U8 reply[64];

	if ( ! WatchRead( watch, PPM_ACKNOWLEDGED, reply ) )
	{
		return ( FALSE );
	}

	if ( watch->Phase == WATCH_CHANGE_ACK_REPLY )
	{
		watch->Pending = watch->NextPending;
		watch->NextPending = 0;
	}

	watch->Phase = WATCH_IDLE;

	return ( TRUE );
}

// --

static S32
WatchAck( struct BridgeWatch *watch, U16 flags )
{
	enum WatchPhase phase;

	phase = flags == PPM_ACK_CHANGE ? WATCH_CHANGE_ACK_REPLY : WATCH_ACK_REPLY;

	return ( ( WatchSend( watch, PPM_ACK, flags, phase ) ) && ( ReadAck( watch ) ) );
}

// --

static S32
ValidReply( U8 command, U8 expected, const U8 *reply )
{
	if ( reply[7] != PPM_COMPLETED )
	{
		return ( TRUE );
	}

	if ( command == PPM_GET_PDOS )
	{
		return ( ( reply[5] <= expected ) && ( ! ( reply[5] % PPM_PDO_SIZE ) ) );
	}

	return ( reply[5] == expected );
}

// --

static S32
WatchCommand( struct BridgeWatch *watch, U8 command, U32 parameter, U8 expected, U8 *data, U8 *actual )
{
	U8 reply[64];
	U8 status;

	watch->CommandErrors = watch->ErrorEvents;
	watch->Command = command;
	watch->Expected = expected;

	if ( ( ! WatchSend( watch, command, parameter, WATCH_COMMAND_REPLY ) ) ||
		( ! WatchRead( watch, PPM_COMPLETED, reply ) ) )
	{
		return ( 0 );
	}

	if ( ! ValidReply( command, expected, reply ) )
	{
		fputs( "Invalid Type-C Bridge PPM response length.\n", stderr );

		return ( 0 );
	}

	status = reply[7];

	if ( status == PPM_COMPLETED )
	{
		if ( actual )
		{
			*actual = reply[5];
		}

		if ( reply[5] )
		{
			memcpy( data, reply + 8, reply[5] );
		}
	}

	if ( ( command == PPM_GET_ERROR_STATUS ) && ( status == PPM_COMPLETED ) )
	{
		watch->HandledErrors = watch->CommandErrors;
	}

	watch->Phase = WATCH_COMMAND_RECEIVED;

	if ( ! WatchAck( watch, PPM_ACK_COMMAND ) )
	{
		return ( ( command == PPM_GET_ERROR_STATUS ) && ( status == PPM_COMPLETED ) ? -1 : 0 );
	}

	return ( status );
}

// --

S32
Legacy_BridgeCommand( struct BridgeWatch *watch, U8 command, U32 parameters, U8 expected, U8 *data, U8 *actual )
{
	U8 details[PPM_ERROR_STATUS_LENGTH];
	S32 status;
	S32 details_status;

	status = WatchCommand( watch, command, parameters, expected, data, actual );

	if ( ( command == PPM_GET_ERROR_STATUS ) && ( ( status == PPM_COMPLETED ) || ( status == -1 ) ) )
	{
		Legacy_BridgeShowError( 0, data );

		if ( status == -1 )
		{
			fputs( "Error status acknowledgment unconfirmed.\n", stderr );
		}
	}
	else if ( status == ( PPM_COMPLETED | PPM_ERROR ) )
	{
		details_status = 0;

		if ( command != PPM_GET_ERROR_STATUS )
		{
			details_status = WatchCommand( watch, PPM_GET_ERROR_STATUS, 0, sizeof( details ), details, NULL );
		}

		if ( ( details_status == PPM_COMPLETED ) || ( details_status == -1 ) )
		{
			Legacy_BridgeShowError( command, details );

			if ( details_status == -1 )
			{
				fputs( "Error status acknowledgment unconfirmed.\n", stderr );
			}
		}
		else
		{
			fprintf( stderr, "PPM command 0x%02X failed (error details unavailable).\n", (unsigned) command );
		}
	}
	else if ( status == ( PPM_COMPLETED | PPM_NOT_SUPPORTED ) )
	{
		fprintf( stderr, "PPM command 0x%02X is not supported.\n", (unsigned) command );
	}

	return ( status == PPM_COMPLETED );
}

// --

static S32
FinishReset( struct BridgeWatch *watch )
{
	U8 reply[64];

	if ( ! WatchRead( watch, PPM_RESET_COMPLETED, reply ) )
	{
		return ( FALSE );
	}

	watch->Phase = WATCH_IDLE;
	watch->Pending = 0;
	watch->NextPending = 0;
	watch->HandledErrors = watch->ErrorEvents;

	return ( Legacy_BridgeCommand( watch, PPM_ENABLE, PPM_COMMAND_ONLY, 0, NULL, NULL ) );
}

// --

static S32
FinishPending( struct BridgeWatch *watch )
{
	U8 reply[64];

	if ( watch->Phase == WATCH_RESET_REPLY )
	{
		return ( FinishReset( watch ) );
	}

	if ( watch->Phase == WATCH_COMMAND_REPLY )
	{
		if ( ( ! WatchRead( watch, PPM_COMPLETED, reply ) ) ||
			( ! ValidReply( watch->Command, watch->Expected, reply ) ) )
		{
			return ( FALSE );
		}

		if ( ( watch->Command == PPM_GET_ERROR_STATUS ) && ( reply[7] == PPM_COMPLETED ) )
		{
			watch->HandledErrors = watch->CommandErrors;

			Legacy_BridgeShowError( 0, reply + 8 );
		}

		watch->Phase = WATCH_COMMAND_RECEIVED;
	}

	if ( watch->Phase == WATCH_COMMAND_RECEIVED )
	{
		return ( WatchAck( watch, PPM_ACK_COMMAND ) );
	}

	if ( ( watch->Phase == WATCH_ACK_REPLY ) || ( watch->Phase == WATCH_CHANGE_ACK_REPLY ) )
	{
		return ( ReadAck( watch ) );
	}

	return ( watch->Phase == WATCH_IDLE );
}

// --

static S32
CancelPending( struct BridgeWatch *watch )
{
	U8 reply[64];

	// Ignore a stale completion of the original command until CANCEL completes.
	if ( ! WatchSend( watch, PPM_CANCEL, 0, WATCH_CANCEL_REPLY ) )
	{
		return ( FALSE );
	}

	if ( ! WatchRead( watch, PPM_COMPLETED | PPM_CANCELLED, reply ) )
	{
		return ( FALSE );
	}

	watch->Phase = WATCH_COMMAND_RECEIVED;

	return ( WatchAck( watch, PPM_ACK_COMMAND ) );
}

// --

static S32
ResetPPM( struct BridgeWatch *watch )
{
	return ( ( WatchSend( watch, PPM_RESET, 0, WATCH_RESET_REPLY ) ) && ( FinishReset( watch ) ) );
}

// --

static void
StartTimer( struct TimeRequest *timer, U32 seconds )
{
	timer->Request.io_Command = TR_ADDREQUEST;
	timer->Time.Seconds = seconds;
	timer->Time.Microseconds = 0;

	SendIO( &timer->Request );
}

// --

static void
StopTimer( struct TimeRequest *timer )
{
	if ( ! CheckIO( &timer->Request ) )
	{
		AbortIO( &timer->Request );
	}

	WaitIO( &timer->Request );
}

// --

static S32
RefreshProvider( struct BridgeWatch *watch, U8 connector, const U8 *status )
{
	const char *kind;
	U8 data[PPM_MAX_DATA];
	U8 length;
	U32 offset;
	U32 count;
	U32 flags;
	U32 parameters;

	flags = PPM_SOURCE_PDOS;
	kind = "current local Source";

	if ( ( status[2] & PPM_STATUS_CONNECTED ) && ( ! ( status[2] & PPM_STATUS_PROVIDER ) ) )
	{
		flags |= PPM_PARTNER_PDOS;
		kind = "partner Source";
	}

	for ( offset = 0; offset < 256; offset += count )
	{
		count = 256 - offset;

		if ( count > PPM_MAX_DATA / PPM_PDO_SIZE )
		{
			count = PPM_MAX_DATA / PPM_PDO_SIZE;
		}

		parameters = connector | flags | ( offset << PPM_PDO_OFFSET_SHIFT ) | ( ( count - 1 ) << PPM_PDO_COUNT_SHIFT );

		if ( ! Legacy_BridgeCommand( watch, PPM_GET_PDOS, parameters, count * PPM_PDO_SIZE, data, &length ) )
		{
			return ( FALSE );
		}

		if ( ( length ) || ( ! offset ) )
		{
			Legacy_BridgeShowPDOPage( connector, offset, kind, data, length, TRUE );
		}

		if ( length < count * PPM_PDO_SIZE )
		{
			break;
		}
	}

	return ( TRUE );
}

// --

static void
ShowChanges( U32 changes )
{
	static const char *const names[16] =
	{
		[2] = "power operation mode",
		[5] = "provider capabilities",
		[6] = "negotiated power level",
		[7] = "PD hard reset complete",
		[11] = "connector partner",
		[12] = "power direction",
		[14] = "connection",
		[15] = "connector error"
	};

	U32 bit;

	for ( bit = 0; bit < 16; bit++ )
	{
		if ( ( changes & ( 1U << bit ) ) && ( names[bit] ) )
		{
			printf( "  Changed: %s\n", names[bit] );
		}
	}
}

// --

static S32
HandleEvent( struct BridgeWatch *watch )
{
	U8 status[PPM_STATUS_SIZE];
	U8 details[PPM_ERROR_STATUS_LENGTH];
	U8 connector;
	U32 changes;

	connector = watch->Pending;
	changes = 0;

	if ( connector )
	{
		if ( ! Legacy_BridgeCommand( watch, PPM_STATUS, connector, sizeof( status ), status, NULL ) )
		{
			return ( FALSE );
		}

		changes = status[0] | ( (U32) status[1] << 8 );
	}

	if ( ( watch->ErrorEvents != watch->HandledErrors ) || ( changes & PPM_CHANGE_ERROR ) )
	{
		if ( ! Legacy_BridgeCommand( watch, PPM_GET_ERROR_STATUS, 0, sizeof( details ), details, NULL ) )
		{
			return ( FALSE );
		}

	}

	if ( connector )
	{
		printf( "Connector %u change flags 0x%04X\n", (unsigned) connector, (unsigned) changes );

		ShowChanges( changes );

		Legacy_BridgeShowStatus( connector, status );

		if ( ( changes & PPM_CHANGE_PROVIDER ) && ( ! RefreshProvider( watch, connector, status ) ) )
		{
			return ( FALSE );
		}

		if ( ! WatchAck( watch, PPM_ACK_CHANGE ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
WatchEvents( struct BridgeWatch *watch, U32 count )
{
	U8 reply[64];
	U32 index;

	for ( index = 0; index < count; index++ )
	{
		if ( ( ! watch->Pending ) && ( watch->ErrorEvents == watch->HandledErrors ) && ( ! WatchRead( watch, 0, reply ) ) )
		{
			return ( FALSE );
		}

		if ( ! HandleEvent( watch ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
DrainEvents( struct BridgeWatch *watch )
{
	while ( ( watch->Pending ) || ( watch->ErrorEvents != watch->HandledErrors ) )
	{
		if ( ! HandleEvent( watch ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32 BillboardEnable( struct BridgeWatch *watch, S32 enable );

// --

static S32
FinishSession( struct BridgeWatch *watch )
{
	S32 settled;
	S32 restored;

	watch->Cleanup = TRUE;
	settled = watch->Phase == WATCH_IDLE;
	restored = ! watch->EnableAttempted;

	if ( ( Available( watch ) ) && ( watch->Halted ) )
	{
		if ( ! USB2_EPRes_Destall( watch->Input ) )
		{
			return ( FALSE );
		}
	}

	if ( ( ! settled ) && ( Available( watch ) ) )
	{
		StartTimer( watch->Timer, PPM_RECOVER_SECONDS );

		settled = FinishPending( watch );

		StopTimer( watch->Timer );
	}

	if ( ( ! settled ) && ( Available( watch ) ) && ( watch->Phase == WATCH_COMMAND_REPLY ) )
	{
		StartTimer( watch->Timer, PPM_RECOVER_SECONDS );

		settled = CancelPending( watch );

		StopTimer( watch->Timer );
	}

	if ( Available( watch ) )
	{
		StartTimer( watch->Timer, PPM_RESTORE_SECONDS );

		settled = ( settled ) && ( DrainEvents( watch ) );

		if ( ( watch->EnableAttempted ) && ( ( settled ) || ( watch->Billboard ) ) )
		{
			restored = watch->Billboard ? BillboardEnable( watch, FALSE ) :
				Legacy_BridgeCommand( watch, PPM_ENABLE, PPM_COMMAND_ONLY, 0, NULL, NULL );
			settled = ( settled ) && ( restored ) && ( DrainEvents( watch ) );
		}

		StopTimer( watch->Timer );
	}

	if ( ( Available( watch ) ) && ( ( ! settled ) || ( ! restored ) ) )
	{
		fputs( "Type-C Bridge state is unconfirmed. Use bridge reset if this host owns the PPM.\n", stderr );
	}

	return ( ( settled ) && ( restored ) && ( ! watch->Detached ) );
}

// --

static S32
RunPPM( struct BridgeWatch *watch, U32 count, U32 seconds, int argc, char **argv )
{
	S32 result;
	S32 reset;
	S32 finished;

	reset = ! strcmp( argv[0], "reset" );

	StartTimer( watch->Timer, seconds );

	if ( reset )
	{
		result = ResetPPM( watch );
	}
	else
	{
		result = Legacy_BridgeCommand( watch, PPM_ENABLE, count ? PPM_WATCH_NOTIFICATIONS : PPM_COMMAND_ONLY, 0, NULL, NULL );

		if ( result )
		{
			result = count ? WatchEvents( watch, count ) : Legacy_BridgeRunQuery( watch, watch->Connectors, argc, argv );
		}
	}

	StopTimer( watch->Timer );

	finished = FinishSession( watch );
	result = ( result ) && ( finished );

	if ( reset )
	{
		if ( result )
		{
			puts( "Type-C Bridge PPM reset confirmed. Command-completion notifications enabled." );
		}
		else
		{
			fputs( "Could not confirm Type-C Bridge reset and initialization.\n", stderr );
		}
	}

	return ( result );
}

// --

static S32
ReadBOS( struct BridgeWatch *watch, U8 *data, U16 length )
{
	return ( WatchControl( watch, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Device,
		REQCODE_Get_Descriptor, DSCTYPE_BOS << 8, 0, data, length, watch->Phase, FALSE ) );
}

// --

static S32
ShowBillboard( const U8 *bos, U16 length )
{
	static const char *const states[] =
	{
		"unspecified error", "not attempted or exited", "failed", "configured"
	};

	const U8 *capability;
	const U8 *mode;
	U32 offset;
	U32 size;
	U32 caps;
	U32 index;
	U32 count;
	U32 state;
	S32 found;

	if ( ( bos[0] != 5 ) || ( bos[1] != DSCTYPE_BOS ) || ( ( bos[2] | ( bos[3] << 8 ) ) != length ) )
	{
		return ( FALSE );
	}

	caps = 0;
	found = FALSE;

	for ( offset = 5; offset < length; offset += size )
	{
		capability = bos + offset;
		size = capability[0];

		if ( ( size < 3 ) || ( size > length - offset ) || ( capability[1] != DSCTYPE_Device_Capability ) )
		{
			return ( FALSE );
		}

		caps++;

		if ( capability[2] != USB2_CAP_BILLBOARD )
		{
			continue;
		}

		if ( ( found ) || ( size < USB2_BILLBOARD_HEADER_SIZE ) ||
			( size != USB2_BILLBOARD_HEADER_SIZE + 4U * capability[4] ) )
		{
			return ( FALSE );
		}

		found = TRUE;
		count = capability[4];

		printf( "Billboard reports %u modes, preferred index 0x%02X.\n", (unsigned) count, capability[5] );

		for ( index = 0; index < count; index++ )
		{
			mode = capability + USB2_BILLBOARD_HEADER_SIZE + index * 4;
			state = ( capability[8 + index / 4] >> ( ( index % 4 ) * 2 ) ) & 3;

			printf( "  SVID 0x%04X, mode %u: %s\n", mode[0] | ( mode[1] << 8 ), mode[2], states[state] );
		}
	}

	if ( caps != bos[4] )
	{
		return ( FALSE );
	}

	if ( ! found )
	{
		puts( "The live BOS has no Billboard capability." );
	}

	return ( TRUE );
}

// --

static S32
BillboardChange( struct BridgeWatch *watch )
{
	U8 header[5];
	U8 *bos;
	U16 length;
	S32 result;

	if ( ( ! ReadBOS( watch, header, sizeof( header ) ) ) || ( header[0] != sizeof( header ) ) ||
		( header[1] != DSCTYPE_BOS ) )
	{
		return ( FALSE );
	}

	length = header[2] | ( header[3] << 8 );

	if ( length < sizeof( header ) )
	{
		return ( FALSE );
	}

	bos = malloc( length );

	if ( ! bos )
	{
		return ( FALSE );
	}

	result = ReadBOS( watch, bos, length ) && ShowBillboard( bos, length );

	free( bos );

	return ( result );
}

// --

static S32
BillboardEnable( struct BridgeWatch *watch, S32 enable )
{
	return ( WatchControl( watch, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		BRIDGE_ENABLE_BILLBOARD, enable, watch->Number, NULL, 0, watch->Phase, enable ) );
}

// --

static S32
WatchBillboard( struct BridgeWatch *watch, U32 count )
{
	U8 reply[64];
	S32 result;
	S32 finished;

	StartTimer( watch->Timer, PPM_WATCH_DEFAULT_SECONDS );

	result = BillboardEnable( watch, TRUE );

	while ( ( result ) && ( watch->BillboardEvents < count ) )
	{
		result = WatchRead( watch, 0, reply );

		if ( result )
		{
			result = DrainEvents( watch );
		}
	}

	StopTimer( watch->Timer );

	finished = FinishSession( watch );

	return ( ( result ) && ( finished ) );
}

// --

static S32
RunBridge( struct USB2_Register *reg, const struct LegacyTarget *target, U32 connectors,
	S32 billboard, U32 count, U32 seconds, int argc, char **argv )
{
	struct BridgeWatch watch;
	struct USB2_EPResource *control;
	struct MsgPort *port;

	S32 result;

	result = FALSE;
	control = reg->Res_Control;

	if ( ( ! control ) || ( ! control->SetupData ) || ( ! control->IORequests ) || ( ! control->IORequests[0] ) )
	{
		return ( FALSE );
	}

	memset( &watch, 0, sizeof( watch ) );

	watch.Registration = reg;
	watch.Number = target->Interface.IFC_Num;
	watch.Connectors = connectors;
	watch.Billboard = billboard;
	watch.Input = Legacy_InterruptInput( reg, target );

	if ( ! watch.Input )
	{
		return ( FALSE );
	}

	if ( watch.Input->EndPointMax != 64 )
	{
		goto release_input;
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto release_input;
	}

	watch.Timer = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *watch.Timer ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! watch.Timer )
	{
		goto free_port;
	}

	if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, (PTR) watch.Timer, 0 ) )
	{
		goto free_timer;
	}

	result = billboard ? WatchBillboard( &watch, count ) : RunPPM( &watch, count, seconds, argc, argv );

	CloseDevice( &watch.Timer->Request );

free_timer:
	FreeSysObject( ASOT_IOREQUEST, watch.Timer );

free_port:
	FreeSysObject( ASOT_PORT, port );

release_input:
	USB2_EPRes_Release( watch.Input );

	return ( result );
}

// --

S32
Legacy_BridgeBillboard( struct USB2_Register *reg, const struct LegacyTarget *target, U32 connectors, int argc, char **argv )
{
	U32 count;

	count = 1;

	if ( ( argc > 1 ) || ( ( argc == 1 ) &&
		( ( ! Legacy_Number( argv[0], PPM_WATCH_MAX_EVENTS, &count ) ) || ( ! count ) ) ) )
	{
		return ( FALSE );
	}

	return ( RunBridge( reg, target, connectors, TRUE, count, 0, 0, NULL ) );
}

// --

S32
Legacy_BridgePPM( struct USB2_Register *reg, const struct LegacyTarget *target, U32 connectors, int argc, char **argv )
{
	U32 count;
	U32 seconds;

	count = 0;
	seconds = PPM_QUERY_SECONDS;

	if ( ! strcmp( argv[0], "watch" ) )
	{
		seconds = PPM_WATCH_DEFAULT_SECONDS;

		if ( ( ( argc != 2 ) && ( argc != 3 ) ) || ( ! Legacy_Number( argv[1], PPM_WATCH_MAX_EVENTS, &count ) ) ||
			( ! count ) || ( ( argc == 3 ) && ( ! Legacy_Number( argv[2], PPM_WATCH_MAX_SECONDS, &seconds ) ) ) ||
			( ! seconds ) )
		{
			return ( FALSE );
		}
	}
	else if ( ! strcmp( argv[0], "reset" ) )
	{
		if ( argc != 1 )
		{
			return ( FALSE );
		}
	}
	else if ( ! Legacy_BridgeRunQuery( NULL, connectors, argc, argv ) )
	{
		return ( FALSE );
	}

	return ( ( connectors ) && ( RunBridge( reg, target, connectors, FALSE, count, seconds, argc, argv ) ) );
}

// --
