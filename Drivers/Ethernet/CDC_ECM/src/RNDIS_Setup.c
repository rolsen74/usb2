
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

void
RNDIS_Status( struct devUnit *unit )
{
	U8 response[1024];
	U32 length;
	U32 type;

	length = ReadResponse( unit, response, sizeof( response ), 1000000U );

	if ( ! length )
	{
		return;
	}

	type = CDC_Get32( response );

	if ( type == RNDIS_INDICATE )
	{
		Indication( unit, response, length );
	}
	else if ( ( type == RNDIS_KEEPALIVE ) && ( length >= 12 ) )
	{
		KeepaliveReply( unit, response, 1000000U );
	}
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

static S32
SetPacketFilter( struct devUnit *unit )
{
	U8 request[32];
	U8 response[1024];

	memset( request, 0, sizeof( request ) );

	CDC_Put32( request + 12, 0x0001010e );

	CDC_Put32( request + 16, 4 );

	CDC_Put32( request + 20, 20 );

	CDC_Put32( request + 28, 0x0d );

	return ( ( Command( unit, request, sizeof( request ), RNDIS_SET, response ) ) &&
		( ! CDC_Get32( response + 12 ) ) );
}

// --

static S32 Query( struct devUnit *unit, U32 oid, U8 *data, U32 size );

// --

void
RNDIS_Keepalive( struct devUnit *unit )
{
	U8 request[12];
	U8 response[1024];
	U8 medium[4];
	U64 now;
	U32 length;

	now = Now();

	if ( ! unit->unit_RNDISResetPending )
	{
		if ( now - unit->unit_RNDISActivity < 5000000U )
		{
			return;
		}

		unit->unit_RNDISActivity = now;

		length = Command( unit, request, sizeof( request ), RNDIS_KEEPALIVE, response );

		if ( ( length ) && ( ! CDC_Get32( response + 12 ) ) )
		{
			if ( ( ! unit->unit_ECMLink ) && ( Query( unit, 0x00010114, medium, sizeof( medium ) ) ) )
			{
				unit->unit_ECMLink = CDC_Get32( medium ) == 0;
			}

			return;
		}

		unit->unit_ECMLink = FALSE;
		unit->unit_RNDISResetPending = TRUE;
		unit->unit_RNDISRetry = now;
	}

	if ( now < unit->unit_RNDISRetry )
	{
		return;
	}

	unit->unit_RNDISRetry = now + 5000000U;

	if ( ! unit->unit_RNDISFilterPending )
	{
		length = Command( unit, request, sizeof( request ), RNDIS_RESET, response );

		if ( ( ! length ) || ( CDC_Get32( response + 8 ) ) )
		{
			return;
		}

		unit->unit_RNDISFilterPending = CDC_Get32( response + 12 ) != 0;
	}

	if ( ( unit->unit_RNDISFilterPending ) && ( ! SetPacketFilter( unit ) ) )
	{
		return;
	}

	unit->unit_RNDISFilterPending = FALSE;
	unit->unit_RNDISResetPending = FALSE;

	if ( Query( unit, 0x00010114, medium, sizeof( medium ) ) )
	{
		unit->unit_ECMLink = CDC_Get32( medium ) == 0;
	}
}

// --

static S32
Query( struct devUnit *unit, U32 oid, U8 *data, U32 size )
{
	U8 request[28];
	U8 response[1024];
	U32 length;
	U32 offset;

	memset( request, 0, sizeof( request ) );

	CDC_Put32( request + 12, oid );

	length = Command( unit, request, sizeof( request ), RNDIS_QUERY, response );

	if ( ( length < 24 ) || ( CDC_Get32( response + 12 ) ) || ( CDC_Get32( response + 16 ) != size ) )
	{
		return ( FALSE );
	}

	offset = CDC_Get32( response + 20 );

	if ( ( offset < 16 ) || ( offset > length - 8 ) || ( size > length - 8 - offset ) )
	{
		return ( FALSE );
	}

	memcpy( data, response + 8 + offset, size );

	return ( TRUE );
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

	if ( ( ! Query( unit, 0x01010102, unit->unit_DefaultAddress, 6 ) ) &&
		( ! Query( unit, 0x01010101, unit->unit_DefaultAddress, 6 ) ) )
	{
		return ( FALSE );
	}

	if ( ( unit->unit_DefaultAddress[0] & 1 ) ||
		( ! memcmp( unit->unit_DefaultAddress, zero, sizeof( zero ) ) ) )
	{
		return ( FALSE );
	}

	memcpy( unit->unit_CurrentAddress, unit->unit_DefaultAddress, 6 );

	if ( ! SetPacketFilter( unit ) )
	{
		return ( FALSE );
	}

	if ( Query( unit, 0x00010114, medium, sizeof( medium ) ) )
	{
		unit->unit_ECMLink = CDC_Get32( medium ) == 0;
	}

	unit->unit_ControlNeedsSetup = FALSE;

	return ( TRUE );
}

// --
