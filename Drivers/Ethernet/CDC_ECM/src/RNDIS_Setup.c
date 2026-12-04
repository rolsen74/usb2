
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define RNDIS_INITIALIZE 2
#define RNDIS_HALT 3
#define RNDIS_RESET 6
#define RNDIS_QUERY 4
#define RNDIS_SET 5
#define RNDIS_INDICATE 7
#define RNDIS_KEEPALIVE 8
#define RNDIS_COMPLETE 0x80000000U
#define RNDIS_MEDIA_CONNECT 0x4001000bU
#define RNDIS_MEDIA_DISCONNECT 0x4001000cU
#define RNDIS_CONTROL_TIMEOUT 10000000U
#define RNDIS_FILTER_OPEN_TIMEOUT 2000000U
#define RNDIS_FILTER_RETRY_DELAY 5000000U
#define RNDIS_FILTER_DEFAULT 0x0000000dU
#define RNDIS_FILTER_PROMISCUOUS 0x00000020U
#define RNDIS_OID_PACKET_FILTER 0x0001010eU
#define RNDIS_POLL_INTERVAL 250000U

// --

static U64
Now( void )
{
	struct TimeVal time;

	ITimer->GetUpTime( &time );

	return ( (U64) time.Seconds * 1000000 + time.Microseconds );
}

// --

void
RNDIS_Activity( struct devUnit *unit )
{
	unit->unit_RNDISActivity = Now();
}

// --

static U32
ReadResponse( struct devUnit *unit, U8 *response, U16 capacity, U32 timeout )
{
	U32 actual;
	U32 length;

	if ( ( Wired_ControlTimed( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, 1, 0,
		unit->unit_USBInterface->IFC_Num, response, capacity, &actual, timeout ) ) || ( actual < 8 ) )
	{
		return ( 0 );
	}

	length = CDC_Get32( response + 4 );

	if ( ( length < 8 ) || ( length > actual ) )
	{
		return ( 0 );
	}

	RNDIS_Activity( unit );

	return ( length );
}

// --

static void
Indication( struct devUnit *unit, const U8 *response, U32 length )
{
	U32 status;

	if ( length < 20 )
	{
		return;
	}

	status = CDC_Get32( response + 8 );

	if ( ( status == RNDIS_MEDIA_CONNECT ) || ( status == RNDIS_MEDIA_DISCONNECT ) )
	{
		unit->unit_ECMLink = ( ! unit->unit_RNDISResetPending ) && ( status == RNDIS_MEDIA_CONNECT );
	}
}

// --

static void
KeepaliveReply( struct devUnit *unit, const U8 *response, U32 timeout )
{
	U8 reply[16];

	CDC_Put32( reply, RNDIS_KEEPALIVE | RNDIS_COMPLETE );

	CDC_Put32( reply + 4, sizeof( reply ) );

	memcpy( reply + 8, response + 8, 4 );

	CDC_Put32( reply + 12, 0 );

	Wired_ControlTimed( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0, 0, unit->unit_USBInterface->IFC_Num, reply, sizeof( reply ), NULL, timeout );
}

// --

S32
RNDIS_ResponseAvailable( const U8 *data, U32 length )
{
	return ( ( length >= 8 ) &&
		( ( ( CDC_Get32( data ) == 1 ) && ( ! CDC_Get32( data + 4 ) ) ) ||
		  ( ( data[0] == 0xa1 ) && ( data[1] == 1 ) ) ) );
}

// --

static S32
CheckNotification( struct devUnit *unit )
{
	struct USB2_EPResource *notify;
	struct USB2_IORequest *io;

	S32 ready;
	S32 error;

	notify = unit->unit_ECMNotify;

	if ( ! notify )
	{
		return ( FALSE );
	}

	io = notify->IORequests[0];
	ready = FALSE;

	if ( unit->unit_ECMPending )
	{
		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			return ( FALSE );
		}

		unit->unit_ECMPending = FALSE;

		error = IExec->WaitIO( (PTR) io );

		if ( error == USB2Err_Device_Detached )
		{
			return ( -1 );
		}

		if ( error == USB2Err_Host_Stall )
		{
			return ( -2 );
		}
		else if ( ( ! error ) && ( io->io_Actual <= notify->EndPointMax ) )
		{
			ready = RNDIS_ResponseAvailable( notify->Buffers[0], io->io_Actual );
		}
	}

	io->io_Command = CMD_READ;
	io->io_Data = notify->Buffers[0];
	io->io_Length = notify->EndPointMax;
	io->io_TimeOut = 0;
	unit->unit_ECMPending = TRUE;

	IExec->SendIO( (PTR) io );

	return ( ready );
}

// --

static U32
Command( struct devUnit *unit, U8 *request, U16 size, U32 type, U8 *response )
{
	U64 deadline;
	U64 next_poll;
	U64 now;
	U32 id;
	U32 length;
	U32 reply;
	S32 notice;
	S32 polling;

	deadline = Now() + RNDIS_CONTROL_TIMEOUT;
	id = type == RNDIS_RESET ? 0 : ++unit->unit_RNDISRequest;

	CDC_Put32( request, type );

	CDC_Put32( request + 4, size );

	CDC_Put32( request + 8, id );

	if ( Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0, 0, unit->unit_USBInterface->IFC_Num, request, size ) )
	{
		return ( 0 );
	}

	next_poll = Now() + RNDIS_POLL_INTERVAL;
	polling = ! unit->unit_ECMNotify;

	for ( ;; )
	{
		now = Now();

		if ( now >= deadline )
		{
			break;
		}

		notice = polling ? FALSE : CheckNotification( unit );

		if ( notice == -1 )
		{
			break;
		}

		if ( notice == -2 )
		{
			polling = TRUE;
			notice = FALSE;
		}

		if ( ( ! notice ) && ( now < next_poll ) )
		{
			IDOS->Delay( 1 );

			continue;
		}

		now = Now();

		if ( now >= deadline )
		{
			break;
		}

		// Slow polling preserves controllers that omit the interrupt notification.
		next_poll = now + RNDIS_POLL_INTERVAL;
		length = ReadResponse( unit, response, 1024, MIN( deadline - now, 1000000U ) );

		if ( ( unit->unit_USBControlIOReq->io_Error == USB2Err_Device_Detached ) || ( Now() >= deadline ) )
		{
			break;
		}

		if ( ! length )
		{
			continue;
		}

		reply = CDC_Get32( response );

		if ( reply == RNDIS_INDICATE )
		{
			Indication( unit, response, length );
		}
		else if ( ( reply == RNDIS_KEEPALIVE ) && ( length >= 12 ) )
		{
			now = Now();

			if ( now < deadline )
			{
				KeepaliveReply( unit, response, MIN( deadline - now, 1000000U ) );
			}
		}
		else if ( ( reply == ( type | RNDIS_COMPLETE ) ) && ( length >= 16 ) &&
			( ( type == RNDIS_RESET ) || ( CDC_Get32( response + 8 ) == id ) ) )
		{
			return ( length );
		}
	}

	return ( 0 );
}

// --

void
RNDIS_Halt( struct devUnit *unit )
{
	U8 request[12];

	unit->unit_RNDISInitialized = FALSE;

	CDC_Put32( request, RNDIS_HALT );

	CDC_Put32( request + 4, sizeof( request ) );

	CDC_Put32( request + 8, ++unit->unit_RNDISRequest );

	Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0, 0, unit->unit_USBInterface->IFC_Num, request, sizeof( request ) );
}

// --

static void
PrepareFilter( U8 *request, U32 filter )
{
	CDC_Put32( request + 12, RNDIS_OID_PACKET_FILTER );

	CDC_Put32( request + 16, 4 );

	CDC_Put32( request + 20, 20 );

	CDC_Put32( request + 28, filter );
}

// --

static U32
DesiredFilter( struct devUnit *unit )
{
	return ( __atomic_load_n( &unit->unit_Promiscuous, __ATOMIC_RELAXED ) ?
		RNDIS_FILTER_DEFAULT | RNDIS_FILTER_PROMISCUOUS : RNDIS_FILTER_DEFAULT );
}

// --

static S32
SetPacketFilter( struct devUnit *unit, U32 filter )
{
	U8 request[32];
	U8 response[1024];

	memset( request, 0, sizeof( request ) );

	PrepareFilter( request, filter );

	if ( ( ! Command( unit, request, sizeof( request ), RNDIS_SET, response ) ) || ( CDC_Get32( response + 12 ) ) )
	{
		// The device may have received the SET even if its completion did not arrive.
		unit->unit_RNDISAppliedFilter = 0;

		return ( FALSE );
	}

	unit->unit_RNDISAppliedFilter = filter;
	unit->unit_RNDISFilterRetry = 0;

	return ( TRUE );
}

// --

static const U8 *
QueryValue( const U8 *response, U32 length, U32 size )
{
	U32 offset;

	if ( ( length < 24 ) || ( CDC_Get32( response + 12 ) ) || ( CDC_Get32( response + 16 ) != size ) )
	{
		return ( NULL );
	}

	offset = CDC_Get32( response + 20 );

	if ( ( offset < 16 ) || ( offset > length - 8 ) || ( size > length - 8 - offset ) )
	{
		return ( NULL );
	}

	return ( response + 8 + offset );
}

// --

static S32
Query( struct devUnit *unit, U32 oid, U8 *data, U32 size )
{
	const U8 *value;
	U8 request[28];
	U8 response[1024];
	U32 length;

	memset( request, 0, sizeof( request ) );

	CDC_Put32( request + 12, oid );

	length = Command( unit, request, sizeof( request ), RNDIS_QUERY, response );

	value = QueryValue( response, length, size );

	if ( ! value )
	{
		return ( FALSE );
	}

	memcpy( data, value, size );

	return ( TRUE );
}

// --

enum RNDISControlPhase
{
	RNDIS_IDLE,
	RNDIS_SEND,
	RNDIS_READ,
	RNDIS_WAIT,
	RNDIS_KEEPALIVE_REPLY
};

// --

S32
RNDIS_NotificationReady( struct devUnit *unit, S32 failed )
{
	U64 now;

	now = Now();

	if ( failed )
	{
		unit->unit_RNDISNotifyRetry = now + RNDIS_POLL_INTERVAL;

		return ( FALSE );
	}

	return ( now >= unit->unit_RNDISNotifyRetry );
}

// --

U32
RNDIS_Signals( struct devUnit *unit )
{
	U32 signals;

	signals = 0;

	if ( ( unit->unit_ECMNotify ) && ( ! unit->unit_RNDISNotifyDisabled ) && ( unit->unit_ECMPending ) )
	{
		signals |= unit->unit_ECMNotify->MsgPortBit;
	}

	if ( ( unit->unit_RNDISPhase != RNDIS_IDLE ) && ( unit->unit_RNDISPhase != RNDIS_WAIT ) )
	{
		signals |= unit->unit_USBRegister->Res_Control->MsgPortBit;
	}

	return ( signals );
}

// --

static void
SubmitControl( struct devUnit *unit, U32 phase, U16 length, U64 now )
{
	struct USB2_SetupData *setup;
	struct USB2_IORequest *io;

	S32 read;

	io = unit->unit_USBControlIOReq;
	setup = unit->unit_USBRegister->Res_Control->SetupData;
	read = phase == RNDIS_READ;
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = read ? 1 : 0;
	setup->Value = 0;
	setup->Index = LE_SWAP16( unit->unit_USBInterface->IFC_Num );
	setup->Length = LE_SWAP16( length );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = unit->unit_RNDISControl;
	io->io_Length = length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_TimeOut = unit->unit_RNDISOperation ?
		MIN( 1000000U, unit->unit_RNDISDeadline > now ? unit->unit_RNDISDeadline - now : 1U ) : 1000000U;
	unit->unit_RNDISShorts = io->io_AllowShortPackets;
	io->io_AllowShortPackets = read;
	unit->unit_RNDISPhase = phase;
	unit->unit_RNDISAborting = FALSE;

	if ( phase == RNDIS_READ )
	{
		unit->unit_RNDISResponsePoll = now + RNDIS_POLL_INTERVAL;

		if ( unit->unit_RNDISNotices )
		{
			unit->unit_RNDISNotices--;
		}
	}

	IExec->SendIO( (PTR) io );
}

// --

void
RNDIS_CancelControl( struct devUnit *unit )
{
	struct USB2_IORequest *io;

	if ( ( unit->unit_RNDISPhase != RNDIS_IDLE ) && ( unit->unit_RNDISPhase != RNDIS_WAIT ) )
	{
		io = unit->unit_USBControlIOReq;

		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			IExec->AbortIO( (PTR) io );
		}

		IExec->WaitIO( (PTR) io );

		io->io_Data = NULL;
		io->io_AllowShortPackets = unit->unit_RNDISShorts;
	}

	unit->unit_RNDISPhase = RNDIS_IDLE;
	unit->unit_RNDISOperation = 0;
}

// --

S32
RNDIS_FilterNeedsService( struct devUnit *unit )
{
	return ( ( unit->unit_RNDISInitialized ) && ( ( unit->unit_RNDISOperation == RNDIS_SET ) ||
		( unit->unit_RNDISAppliedFilter != DesiredFilter( unit ) ) ) );
}

// --

static void
StartRuntime( struct devUnit *unit, U32 operation, U32 filter, U64 now, U64 deadline )
{
	U8 *request;
	U16 size;
	U32 id;

	request = unit->unit_RNDISControl;
	size = operation == RNDIS_SET ? 32 : ( operation == RNDIS_QUERY ? 28 : 12 );
	id = operation == RNDIS_RESET ? 0 : ++unit->unit_RNDISRequest;
	unit->unit_RNDISOperation = operation;
	unit->unit_RNDISDeadline = deadline;
	unit->unit_RNDISResponsePoll = now;

	memset( request, 0, size );

	CDC_Put32( request, operation );
	CDC_Put32( request + 4, size );
	CDC_Put32( request + 8, id );

	if ( operation == RNDIS_SET )
	{
		unit->unit_RNDISPendingFilter = filter;

		PrepareFilter( request, unit->unit_RNDISPendingFilter );
	}
	else if ( operation == RNDIS_QUERY )
	{
		CDC_Put32( request + 12, 0x00010114 );
	}

	SubmitControl( unit, RNDIS_SEND, size, now );
}

// --

static S32
FinishFilterSwitch( struct devUnit *unit, U64 deadline )
{
	while ( ( unit->unit_RNDISPhase != RNDIS_IDLE ) && ( Now() < deadline ) )
	{
		RNDIS_Service( unit, FALSE );

		if ( unit->unit_RNDISPhase != RNDIS_IDLE )
		{
			IDOS->Delay( 1 );
		}
	}

	return ( unit->unit_RNDISPhase == RNDIS_IDLE );
}

// --

static void
AbortFilterSwitch( struct devUnit *unit )
{
	struct USB2_IORequest *io;

	if ( unit->unit_RNDISPhase == RNDIS_WAIT )
	{
		RNDIS_Service( unit, FALSE );
	}
	else if ( ! unit->unit_RNDISAborting )
	{
		io = unit->unit_USBControlIOReq;
		unit->unit_RNDISAborting = TRUE;

		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			IExec->AbortIO( (PTR) io );
		}
	}

	unit->unit_RNDISAppliedFilter = 0;
}

// --

S32
RNDIS_EnablePromiscuous( struct devUnit *unit )
{
	U64 deadline;
	U64 now;
	U32 filter;
	S32 accepted;

	if ( ( ! unit->unit_RNDISInitialized ) || ( unit->unit_RNDISResetPending ) || ( CDC_PowerPaused( unit ) ) )
	{
		return ( FALSE );
	}

	deadline = Now() + RNDIS_FILTER_OPEN_TIMEOUT;
	filter = RNDIS_FILTER_DEFAULT | RNDIS_FILTER_PROMISCUOUS;
	accepted = FALSE;
	unit->unit_RNDISFilterSwitch = TRUE;

	if ( ( FinishFilterSwitch( unit, deadline ) ) && ( ! unit->unit_RNDISResetPending ) )
	{
		now = Now();

		if ( now < deadline )
		{
			StartRuntime( unit, RNDIS_SET, filter, now, deadline );

			if ( ! FinishFilterSwitch( unit, deadline ) )
			{
				// The USB timeout starts when the request becomes active, so abort queued work too.
				AbortFilterSwitch( unit );
			}
			else
			{
				accepted = unit->unit_RNDISAppliedFilter == filter;
			}
		}
	}

	if ( accepted )
	{
		__atomic_store_n( &unit->unit_Promiscuous, TRUE, __ATOMIC_RELAXED );
	}

	unit->unit_RNDISFilterSwitch = FALSE;

	return ( accepted );
}

// --

static void
FinishRuntime( struct devUnit *unit, const U8 *response, U32 length, U64 now )
{
	const U8 *value;
	U32 operation;
	S32 success;

	operation = unit->unit_RNDISOperation;
	unit->unit_RNDISOperation = 0;
	unit->unit_RNDISPhase = RNDIS_IDLE;

	if ( ! operation )
	{
		return;
	}

	success = ( length >= 16 ) && ( ! CDC_Get32( response + ( operation == RNDIS_RESET ? 8 : 12 ) ) );

	switch( operation )
	{
		case RNDIS_KEEPALIVE:
			if ( ! success )
			{
				unit->unit_ECMLink = FALSE;
				unit->unit_RNDISResetPending = TRUE;
				unit->unit_RNDISRetry = now;
			}
			break;

		case RNDIS_RESET:
			unit->unit_RNDISFilterPending = success && ( CDC_Get32( response + 12 ) != 0 );

			if ( unit->unit_RNDISFilterPending )
			{
				unit->unit_RNDISAppliedFilter = 0;
			}
			else
			{
				unit->unit_RNDISResetPending = ! success;
			}

			unit->unit_RNDISRetry = success ? now : now + 5000000U;
			unit->unit_RNDISMediaPoll = now;
			break;

		case RNDIS_SET:
			unit->unit_RNDISAppliedFilter = success ? unit->unit_RNDISPendingFilter : 0;
			unit->unit_RNDISFilterRetry = success ? 0 : now + RNDIS_FILTER_RETRY_DELAY;

			if ( unit->unit_RNDISResetPending )
			{
				unit->unit_RNDISFilterPending = ! success;
				unit->unit_RNDISResetPending = ! success;
				unit->unit_RNDISRetry = unit->unit_RNDISFilterRetry;
				unit->unit_RNDISMediaPoll = now;
			}
			break;

		case RNDIS_QUERY:
			value = QueryValue( response, length, 4 );

			if ( value )
			{
				unit->unit_ECMLink = CDC_Get32( value ) == 0;
			}
			break;
	}
}

// --

void
RNDIS_Service( struct devUnit *unit, S32 notified )
{
	struct USB2_IORequest *io;

	U8 *response;
	U64 now;
	U32 length;
	U32 type;
	U32 phase;

	now = Now();
	io = unit->unit_USBControlIOReq;
	response = unit->unit_RNDISControl;
	phase = unit->unit_RNDISPhase;

	if ( ( notified ) && ( unit->unit_RNDISNotices < 255 ) )
	{
		unit->unit_RNDISNotices++;
	}

	if ( ( phase != RNDIS_IDLE ) && ( phase != RNDIS_WAIT ) )
	{
		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			if ( ( unit->unit_RNDISOperation ) && ( now >= unit->unit_RNDISDeadline ) &&
				( ! unit->unit_RNDISAborting ) )
			{
				unit->unit_RNDISAborting = TRUE;

				IExec->AbortIO( (PTR) io );
			}

			return;
		}

		IExec->WaitIO( (PTR) io );

		io->io_Data = NULL;
		io->io_AllowShortPackets = unit->unit_RNDISShorts;
		unit->unit_RNDISPhase = RNDIS_WAIT;

		if ( ( io->io_Error == USB2Err_Device_Detached ) || ( unit->unit_RNDISAborting ) ||
			( ( unit->unit_RNDISFilterSwitch ) && ( unit->unit_RNDISOperation == RNDIS_SET ) &&
			  ( now >= unit->unit_RNDISDeadline ) ) )
		{
			FinishRuntime( unit, response, 0, now );

			return;
		}

		if ( phase == RNDIS_SEND )
		{
			if ( ( io->io_Error ) || ( io->io_Actual != io->io_Length ) )
			{
				FinishRuntime( unit, response, 0, now );

				return;
			}
		}
		else if ( ( phase == RNDIS_READ ) && ( ! io->io_Error ) &&
			( io->io_Actual >= 8 ) && ( io->io_Actual <= sizeof( unit->unit_RNDISControl ) ) )
		{
			length = CDC_Get32( response + 4 );
			type = CDC_Get32( response );

			if ( ( length >= 8 ) && ( length <= io->io_Actual ) )
			{
				unit->unit_RNDISActivity = now;

				if ( type == RNDIS_INDICATE )
				{
					Indication( unit, response, length );
				}
				else if ( ( type == RNDIS_KEEPALIVE ) && ( length >= 12 ) )
				{
					CDC_Put32( response, RNDIS_KEEPALIVE | RNDIS_COMPLETE );
					CDC_Put32( response + 4, 16 );
					CDC_Put32( response + 12, 0 );

					SubmitControl( unit, RNDIS_KEEPALIVE_REPLY, 16, now );

					return;
				}
				else if ( ( unit->unit_RNDISOperation ) && ( length >= 16 ) &&
					( type == ( unit->unit_RNDISOperation | RNDIS_COMPLETE ) ) &&
					( ( unit->unit_RNDISOperation == RNDIS_RESET ) ||
					  ( CDC_Get32( response + 8 ) == unit->unit_RNDISRequest ) ) )
				{
					FinishRuntime( unit, response, length, now );

					return;
				}
			}
		}
	}

	if ( unit->unit_RNDISOperation )
	{
		if ( now >= unit->unit_RNDISDeadline )
		{
			FinishRuntime( unit, response, 0, now );
		}
		else if ( ( unit->unit_RNDISNotices ) || ( now >= unit->unit_RNDISResponsePoll ) )
		{
			SubmitControl( unit, RNDIS_READ, sizeof( unit->unit_RNDISControl ), now );
		}

		return;
	}

	unit->unit_RNDISPhase = RNDIS_IDLE;

	if ( unit->unit_RNDISFilterSwitch )
	{
		return;
	}

	if ( ( ! unit->unit_RNDISResetPending ) && ( unit->unit_RNDISAppliedFilter != DesiredFilter( unit ) ) &&
		( now >= unit->unit_RNDISFilterRetry ) )
	{
		StartRuntime( unit, RNDIS_SET, DesiredFilter( unit ), now, now + RNDIS_CONTROL_TIMEOUT );
	}
	else if ( unit->unit_RNDISNotices )
	{
		SubmitControl( unit, RNDIS_READ, sizeof( unit->unit_RNDISControl ), now );
	}
	else if ( ( unit->unit_RNDISResetPending ) && ( now >= unit->unit_RNDISRetry ) )
	{
		StartRuntime( unit, unit->unit_RNDISFilterPending ? RNDIS_SET : RNDIS_RESET,
			DesiredFilter( unit ), now, now + RNDIS_CONTROL_TIMEOUT );
	}
	else if ( ( ! unit->unit_RNDISResetPending ) && ( now - unit->unit_RNDISActivity >= 5000000U ) )
	{
		unit->unit_RNDISActivity = now;

		StartRuntime( unit, RNDIS_KEEPALIVE, 0, now, now + RNDIS_CONTROL_TIMEOUT );
	}
	else if ( ( ! unit->unit_RNDISResetPending ) && ( now >= unit->unit_RNDISMediaPoll ) )
	{
		unit->unit_RNDISMediaPoll = now + 5000000U;

		StartRuntime( unit, RNDIS_QUERY, 0, now, now + RNDIS_CONTROL_TIMEOUT );
	}
	else if ( ( ( ! unit->unit_ECMPending ) || ( unit->unit_RNDISNotifyDisabled ) ) &&
		( now >= unit->unit_RNDISResponsePoll ) )
	{
		SubmitControl( unit, RNDIS_READ, sizeof( unit->unit_RNDISControl ), now );
	}
}

// --

S32
RNDIS_Setup( struct devUnit *unit )
{
	static const U8 zero[6] = { 0 };

	U8 request[32];
	U8 response[1024];
	U8 medium[4];
	U32 length;

	memset( request, 0, sizeof( request ) );

	CDC_Put32( request + 12, 1 );

	CDC_Put32( request + 20, RNDIS_RECEIVE_MAX );

	length = Command( unit, request, 24, RNDIS_INITIALIZE, response );

	unit->unit_RNDISInitialized = ( length ) && ( ! CDC_Get32( response + 12 ) );

	if ( ( ! unit->unit_RNDISInitialized ) || ( length < 52 ) || ( CDC_Get32( response + 16 ) != 1 ) ||
		( ! ( CDC_Get32( response + 24 ) & 1 ) ) || ( CDC_Get32( response + 28 ) ) ||
		( CDC_Get32( response + 36 ) < RNDIS_HEADER + ETHERNET_MTU ) )
	{
		return ( FALSE );
	}

	if ( ( ! Query( unit, 0x01010101, unit->unit_DefaultAddress, 6 ) ) ||
		( unit->unit_DefaultAddress[0] & 1 ) || ( ! memcmp( unit->unit_DefaultAddress, zero, sizeof( zero ) ) ) )
	{
		memset( unit->unit_DefaultAddress, 0, 6 );
	}

	if ( ( ! Query( unit, 0x01010102, unit->unit_CurrentAddress, 6 ) ) ||
		( unit->unit_CurrentAddress[0] & 1 ) || ( ! memcmp( unit->unit_CurrentAddress, zero, sizeof( zero ) ) ) )
	{
		memcpy( unit->unit_CurrentAddress, unit->unit_DefaultAddress, 6 );
	}

	if ( ! memcmp( unit->unit_CurrentAddress, zero, sizeof( zero ) ) )
	{
		return ( FALSE );
	}

	if ( ! memcmp( unit->unit_DefaultAddress, zero, sizeof( zero ) ) )
	{
		memcpy( unit->unit_DefaultAddress, unit->unit_CurrentAddress, 6 );
	}

	if ( ! SetPacketFilter( unit, DesiredFilter( unit ) ) )
	{
		return ( FALSE );
	}

	if ( Query( unit, 0x00010114, medium, sizeof( medium ) ) )
	{
		unit->unit_ECMLink = CDC_Get32( medium ) == 0;
	}

	unit->unit_RNDISMediaPoll = Now() + 5000000U;
	unit->unit_ControlNeedsSetup = FALSE;

	return ( TRUE );
}

// --
