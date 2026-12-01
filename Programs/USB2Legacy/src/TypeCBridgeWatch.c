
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

#define PPM_CANCEL 0x02
#define PPM_CANCELLED 0x04
#define PPM_COMMAND_ONLY 0x0001U
#define PPM_WATCH_NOTIFICATIONS 0xd8e5U
#define PPM_ACK_CHANGE 1U
#define PPM_ACK_COMMAND 2U
#define PPM_WATCH_DEFAULT_SECONDS 30U
#define PPM_WATCH_MAX_SECONDS 120U
#define PPM_WATCH_MAX_EVENTS 64U
#define PPM_RECOVER_SECONDS 2U
#define PPM_RESTORE_SECONDS 4U

enum WatchPhase
{
	WATCH_IDLE,
	WATCH_COMMAND_REPLY,
	WATCH_COMMAND_RECEIVED,
	WATCH_ACK_REPLY,
	WATCH_CANCEL_REPLY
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
WatchSend( struct BridgeWatch *watch, U8 code, U16 parameter, enum WatchPhase phase )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	U8 command[8];
	S32 success;

	memset( command, 0, sizeof( command ) );

	command[0] = code;
	command[2] = parameter;
	command[3] = parameter >> 8;
	resource = watch->Registration->Res_Control;
	io = resource->IORequests[0];
	setup = resource->SetupData;

	setup->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = BRIDGE_SEND_PPM;
	setup->Value = 0;
	setup->Index = LE_SWAP16( watch->Number );
	setup->Length = LE_SWAP16( sizeof( command ) );
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_Command = CMD_WRITE;
	io->io_Length = sizeof( command );
	io->io_Data = command;
	io->io_TimeOut = 0;
	io->io_AllowShortPackets = FALSE;

	success = WatchIO( watch, resource, phase, ( code == PPM_ENABLE ) && ( parameter == PPM_WATCH_NOTIFICATIONS ) );

	io->io_Data = NULL;

	return ( ( success ) && ( io->io_Actual == sizeof( command ) ) );
}

// --

static S32
WatchRead( struct BridgeWatch *watch, U8 wanted, U8 *reply )
{
	struct USB2_IORequest *io;

	U8 connector;
	U8 status;
	S32 success;

	io = watch->Input->IORequests[0];

	for( ;; )
	{
		io->io_Command = CMD_READ;
		io->io_Data = reply;
		io->io_Length = 64;
		io->io_TimeOut = 0;
		io->io_AllowShortPackets = TRUE;

		success = WatchIO( watch, watch->Input, watch->Phase, FALSE );

		io->io_Data = NULL;

		if ( ( ! success ) || ( io->io_Actual < 4 ) || ( io->io_Actual > 64 ) )
		{
			return ( FALSE );
		}

		if ( reply[0] != BRIDGE_NOTIFY_PPM )
		{
			continue;
		}

		if ( ( io->io_Actual < 8 ) || ( reply[1] ) || ( reply[2] ) || ( reply[3] ) ||
			( reply[4] & 1 ) || ( reply[5] != io->io_Actual - 8 ) || ( reply[6] ) || ( reply[7] & 1 ) )
		{
			return ( FALSE );
		}

		status = reply[7] & ~PPM_BUSY;
		connector = reply[4] >> 1;

		if ( ( ( ! ( status & PPM_COMPLETED ) ) && ( reply[5] ) ) ||
			( ( status & PPM_ACKNOWLEDGED ) && ( status != PPM_ACKNOWLEDGED ) ) )
		{
			return ( FALSE );
		}

		if ( ( wanted == PPM_COMPLETED ) && ( status & PPM_COMPLETED ) )
		{
			watch->Phase = WATCH_COMMAND_RECEIVED;
		}
		else if ( ( wanted == PPM_ACKNOWLEDGED ) && ( status == PPM_ACKNOWLEDGED ) )
		{
			watch->Phase = WATCH_IDLE;
		}

		if ( ( connector ) && ( ( connector >= 16 ) || ( ! ( watch->Connectors & ( 1U << connector ) ) ) ) )
		{
			return ( FALSE );
		}

		if ( ( ! wanted ) && ( status & PPM_COMPLETED ) )
		{
			watch->Phase = WATCH_COMMAND_RECEIVED;

			return ( FALSE );
		}

		if ( ( connector ) && ( ! watch->Cleanup ) )
		{
			if ( ( status ) && ( status != PPM_ERROR ) && ( ! ( status & ( PPM_COMPLETED | PPM_ACKNOWLEDGED ) ) ) )
			{
				return ( FALSE );
			}

			if ( ( watch->Pending ) && ( watch->Pending != connector ) )
			{
				// The PPM may have only one unacknowledged connector.
				return ( FALSE );
			}

			watch->Pending = connector;
		}

		if ( wanted ? ( status & wanted ) : ( watch->Pending != 0 ) )
		{
			return ( TRUE );
		}
	}
}

// --

static S32
WatchAck( struct BridgeWatch *watch, U16 flags )
{
	U8 reply[64];

	if ( ( ! WatchSend( watch, PPM_ACK, flags, WATCH_ACK_REPLY ) ) || ( ! WatchRead( watch, PPM_ACKNOWLEDGED, reply ) ) ||
		( ( reply[7] & ~PPM_BUSY ) != PPM_ACKNOWLEDGED ) )
	{
		return ( FALSE );
	}

	watch->Phase = WATCH_IDLE;

	return ( TRUE );
}

// --

static S32
WatchCommand( struct BridgeWatch *watch, U8 command, U16 parameter, U8 expected, U8 *data )
{
	U8 reply[64];
	S32 valid;

	if ( ( ! WatchSend( watch, command, parameter, WATCH_COMMAND_REPLY ) ) || ( ! WatchRead( watch, PPM_COMPLETED, reply ) ) )
	{
		return ( FALSE );
	}

	watch->Phase = WATCH_COMMAND_RECEIVED;
	valid = ( ( reply[7] & ~PPM_BUSY ) == PPM_COMPLETED ) && ( reply[5] == expected );

	if ( ( valid ) && ( expected ) )
	{
		memcpy( data, reply + 8, expected );
	}

	return ( ( WatchAck( watch, PPM_ACK_COMMAND ) ) && ( valid ) );
}

// --

static S32
FinishPending( struct BridgeWatch *watch )
{
	U8 reply[64];

	if ( watch->Phase == WATCH_COMMAND_REPLY )
	{
		if ( ! WatchRead( watch, PPM_COMPLETED, reply ) )
		{
			return ( FALSE );
		}

		watch->Phase = WATCH_COMMAND_RECEIVED;
	}

	if ( watch->Phase == WATCH_COMMAND_RECEIVED )
	{
		return ( WatchAck( watch, PPM_ACK_COMMAND ) );
	}

	if ( watch->Phase == WATCH_ACK_REPLY )
	{
		if ( ( ! WatchRead( watch, PPM_ACKNOWLEDGED, reply ) ) || ( ( reply[7] & ~PPM_BUSY ) != PPM_ACKNOWLEDGED ) )
		{
			return ( FALSE );
		}

		watch->Phase = WATCH_IDLE;
	}

	return ( TRUE );
}

// --

static S32
CancelPending( struct BridgeWatch *watch )
{
	U8 reply[64];

	if ( ( ! WatchSend( watch, PPM_CANCEL, 0, WATCH_CANCEL_REPLY ) ) ||
		( ! WatchRead( watch, PPM_CANCELLED, reply ) ) ||
		( ( reply[7] & ~PPM_BUSY ) != ( PPM_COMPLETED | PPM_CANCELLED ) ) || ( reply[5] ) )
	{
		return ( FALSE );
	}

	watch->Phase = WATCH_COMMAND_RECEIVED;

	return ( WatchAck( watch, PPM_ACK_COMMAND ) );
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
WatchEvents( struct BridgeWatch *watch, U32 count )
{
	U8 reply[64];
	U8 status[PPM_STATUS_SIZE];
	U8 connector;
	U32 index;

	if ( ! WatchCommand( watch, PPM_ENABLE, PPM_WATCH_NOTIFICATIONS, 0, NULL ) )
	{
		return ( FALSE );
	}

	for ( index = 0 ; index < count ; index++ )
	{
		if ( ( ! watch->Pending ) && ( ! WatchRead( watch, 0, reply ) ) )
		{
			return ( FALSE );
		}

		connector = watch->Pending;

		if ( ! WatchCommand( watch, PPM_STATUS, connector, sizeof( status ), status ) )
		{
			return ( FALSE );
		}

		// Once the connector ACK is sent, its response can carry the next change.
		watch->Pending = 0;

		if ( ! WatchAck( watch, PPM_ACK_CHANGE ) )
		{
			return ( FALSE );
		}

		printf( "Connector %u change flags 0x%04X\n", (unsigned) connector,
			(unsigned) ( status[0] | ( (U16) status[1] << 8 ) ) );

		Legacy_BridgeShowStatus( connector, status );
	}

	return ( TRUE );
}

// --

static S32
RunWatch( struct BridgeWatch *watch, U32 count, U32 seconds )
{
	S32 result;
	S32 settled;
	S32 restored;

	StartTimer( watch->Timer, seconds );

	result = WatchEvents( watch, count );

	StopTimer( watch->Timer );

	if ( ! result )
	{
		fputs( "Type-C Bridge watch ended before all changes were read and acknowledged.\n", stderr );
	}

	if ( ! watch->EnableAttempted )
	{
		return ( FALSE );
	}

	watch->Cleanup = TRUE;
	settled = TRUE;
	restored = FALSE;

	if ( ( Available( watch ) ) && ( watch->Halted ) )
	{
		USB2_EPRes_Destall( watch->Input );
	}

	if ( ( Available( watch ) ) && ( watch->Phase != WATCH_IDLE ) )
	{
		StartTimer( watch->Timer, PPM_RECOVER_SECONDS );

		settled = FinishPending( watch );

		StopTimer( watch->Timer );
	}

	if ( ( ! settled ) && ( Available( watch ) ) &&
		( ( watch->Phase == WATCH_COMMAND_REPLY ) || ( watch->Phase == WATCH_COMMAND_RECEIVED ) ) )
	{
		StartTimer( watch->Timer, PPM_RECOVER_SECONDS );

		settled = ( watch->Phase == WATCH_COMMAND_RECEIVED ) ? FinishPending( watch ) : CancelPending( watch );

		StopTimer( watch->Timer );
	}

	if ( ( settled ) && ( Available( watch ) ) )
	{
		StartTimer( watch->Timer, PPM_RESTORE_SECONDS );

		restored = WatchCommand( watch, PPM_ENABLE, PPM_COMMAND_ONLY, 0, NULL );

		StopTimer( watch->Timer );
	}

	if ( ( Available( watch ) ) && ( ! restored ) )
	{
		fputs( "Could not confirm restoration of the Type-C Bridge notification mask.\n", stderr );
	}

	return ( ( result ) && ( settled ) && ( restored ) && ( ! watch->Detached ) );
}

// --

S32
Legacy_BridgeWatch( struct USB2_Register *reg, const struct LegacyTarget *target, U32 connectors, int argc, char **argv )
{
	struct BridgeWatch watch;
	struct USB2_EPResource *control;
	struct MsgPort *port;

	U32 count;
	U32 seconds;
	S32 result;

	seconds = PPM_WATCH_DEFAULT_SECONDS;
	result = FALSE;

	if ( ( ( argc != 1 ) && ( argc != 2 ) ) || ( ! Legacy_Number( argv[0], PPM_WATCH_MAX_EVENTS, &count ) ) || ( ! count ) ||
		( ( argc == 2 ) && ( ( ! Legacy_Number( argv[1], PPM_WATCH_MAX_SECONDS, &seconds ) ) || ( ! seconds ) ) ) )
	{
		fputs( "Choose a Type-C Bridge watch count of 1-64 and an optional timeout of 1-120 seconds.\n", stderr );

		return ( FALSE );
	}

	control = reg->Res_Control;

	if ( ( ! connectors ) || ( ! control ) || ( ! control->SetupData ) ||
		( ! control->IORequests ) || ( ! control->IORequests[0] ) )
	{
		return ( FALSE );
	}

	memset( &watch, 0, sizeof( watch ) );

	watch.Registration = reg;
	watch.Number = target->Interface.IFC_Num;
	watch.Connectors = connectors;
	watch.Input = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, watch.Number,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In, TAG_END );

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

	result = RunWatch( &watch, count, seconds );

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
