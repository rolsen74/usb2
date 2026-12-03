
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"

// --

#define MBIM_FRAGMENT_HEADER 20U
#define MBIM_HOST_ERROR 4U
#define MBIM_ERROR_TIMEOUT_FRAGMENT 1U
#define MBIM_ERROR_FRAGMENT_SEQUENCE 2U
#define MBIM_ERROR_LENGTH 3U
#define MBIM_ERROR_CANCEL 7U
#define MBIM_FRAGMENT_US 1250000U
#define MBIM_RESPONSE_US 12000000U
#define MBIM_SCAN_US 240000000U
#define MBIM_NOTIFY_US 2000000U
#define MBIM_CONTROL_US 3000000U

static void SendHostError( struct Session *session, U32 transaction, U32 code );

// --

static S32
TimedIO( struct Session *session, struct USB2_IORequest *io, U32 timeout )
{
	struct IORequest *usb;
	struct IORequest *timer;

	U32 mask;
	S32 timedOut;
	S32 error;

	usb = (PTR) io;
	timer = &session->Timer->Request;
	mask = ( 1UL << usb->io_Message.mn_ReplyPort->mp_SigBit ) |
		( 1UL << timer->io_Message.mn_ReplyPort->mp_SigBit );
	timer->io_Command = TR_ADDREQUEST;
	session->Timer->Time.Seconds = timeout / 1000000U;
	session->Timer->Time.Microseconds = timeout % 1000000U;
	io->io_TimeOut = timeout;

	SendIO( timer );

	SendIO( usb );

	while( ( ! CheckIO( usb ) ) && ( ! CheckIO( timer ) ) )
	{
		Wait( mask );
	}

	timedOut = ! CheckIO( usb );

	if ( timedOut )
	{
		AbortIO( usb );
	}

	error = WaitIO( usb );

	if ( ! CheckIO( timer ) )
	{
		AbortIO( timer );
	}

	WaitIO( timer );

	return ( timedOut ? USB2Err_Host_Timeout : error );
}

// --

static U32
Control( struct Session *session, U8 type, U8 code, U8 *data, U16 size, U32 timeout )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 error;
	BOOL read;

	read = ( type & REQTYPE_Read ) != 0;
	resource = session->Registration->Res_Control;
	io = resource->IORequests[0];
	setup = resource->SetupData;
	setup->RequestType = type;
	setup->RequestCode = code;
	setup->Value = 0;
	setup->Index = LE_SWAP16( session->Interface );
	setup->Length = LE_SWAP16( size );
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = size;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_AllowShortPackets = read;

	error = TimedIO( session, io, timeout );

	io->io_Data = NULL;

	if ( ( error ) || ( io->io_Actual > size ) )
	{
		return ( 0 );
	}

	return ( io->io_Actual );
}

// --

BOOL
MBIM_GetAlternate( struct Session *session, U8 *alternate )
{
	return ( Control( session, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
		REQCODE_Get_Interface, alternate, 1, MBIM_CONTROL_US ) == 1 );
}

// --

static BOOL
SendControl( struct Session *session, U8 *data, U16 size, U32 timeout )
{
	return ( Control( session, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface, 0, data, size, timeout ) == size );
}

// --

static U32
Now( struct Session *session )
{
	struct TimeVal time;

	session->Clock->GetUpTime( &time );

	return ( (U32) time.Seconds * 1000000U + time.Microseconds );
}

// --

static U32
TimeRemaining( struct Session *session, U32 start, U32 timeout, U32 limit )
{
	U32 elapsed;
	U32 remaining;

	elapsed = Now( session ) - start;

	if ( elapsed >= timeout )
	{
		return ( 0 );
	}

	remaining = timeout - elapsed;

	return ( remaining < limit ? remaining : limit );
}

// --

U32
MBIM_Response( struct Session *session, U8 *buffer, U32 type, U32 transaction, BOOL scan )
{
	struct USB2_IORequest *io;
	struct USB2_IORequest *control;

	const U8 *notify;
	U8 *fragment;
	U32 actual;
	U32 declared;
	U32 remaining;
	U32 start;
	U32 last;
	U32 total;
	U32 next;
	U32 length;
	U32 expected;
	U32 chunk;
	U32 fragments;
	U32 overhead;
	U32 capacity;
	U32 timeout;
	U32 notify_limit;
	U32 host_error;

	io = session->Notify->IORequests[0];
	control = session->Registration->Res_Control->IORequests[0];
	notify = session->Notify->Buffers[0];
	fragment = session->Fragment;
	total = 0;
	next = 0;
	host_error = 0;
	length = 0;
	expected = 0;
	timeout = scan ? MBIM_SCAN_US : MBIM_RESPONSE_US;
	notify_limit = scan ? timeout : MBIM_NOTIFY_US;

	start = Now( session );
	last = start;

	for( ;; )
	{
		remaining = TimeRemaining( session, start, timeout, notify_limit );

		if ( next )
		{
			remaining = TimeRemaining( session, last, MBIM_FRAGMENT_US, remaining );
		}

		if ( ! remaining )
		{
			break;
		}

		if ( ! session->PendingResponses )
		{
			io->io_Command = CMD_READ;
			io->io_Data = session->Notify->Buffers[0];
			io->io_Length = session->Notify->EndPointMax;

			if ( TimedIO( session, io, remaining ) )
			{
				break;
			}

			if ( ( io->io_Actual != 8 ) || ( Get32( notify ) != 0x01a1U ) ||
				( Get32( notify + 4 ) != session->Interface ) )
			{
				continue;
			}

			session->PendingResponses++;
		}

		remaining = TimeRemaining( session, start, timeout, MBIM_CONTROL_US );

		if ( next )
		{
			remaining = TimeRemaining( session, last, MBIM_FRAGMENT_US, remaining );
		}

		if ( ! remaining )
		{
			break;
		}

		actual = Control( session, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, 1, fragment, session->Size, remaining );

		if ( ( ! control->io_Error ) || ( control->io_Error == USB2Err_Host_Stall ) )
		{
			session->PendingResponses--;
		}

		if ( control->io_Error == USB2Err_Host_Stall )
		{
			continue;
		}

		if ( ( actual < 12 ) || ( ! TimeRemaining( session, start, timeout, timeout ) ) ||
			( ( next ) && ( ! TimeRemaining( session, last, MBIM_FRAGMENT_US, MBIM_FRAGMENT_US ) ) ) )
		{
			break;
		}

		if ( Get32( fragment + 8 ) != transaction )
		{
			continue;
		}

		if ( Get32( fragment ) == MBIM_FUNCTION_ERROR )
		{
			return ( 0 );
		}

		if ( Get32( fragment ) != type )
		{
			continue;
		}

		declared = Get32( fragment + 4 );

		if ( ( declared < 12 ) || ( declared > actual ) )
		{
			host_error = MBIM_ERROR_LENGTH;
			break;
		}

		if ( type != MBIM_COMMAND_DONE )
		{
			if ( declared != 16 )
			{
				host_error = MBIM_ERROR_LENGTH;
				break;
			}

			memcpy( buffer, fragment, declared );

			return ( declared );
		}

		if ( declared < MBIM_FRAGMENT_HEADER )
		{
			host_error = MBIM_ERROR_LENGTH;
			break;
		}

		fragments = Get32( fragment + 12 );

		if ( ( ! fragments ) || ( Get32( fragment + 16 ) != next ) || ( ( next ) && ( fragments != total ) ) )
		{
			host_error = MBIM_ERROR_FRAGMENT_SEQUENCE;
			break;
		}

		if ( ! next )
		{
			if ( declared < MBIM_COMMAND_HEADER )
			{
				host_error = MBIM_ERROR_LENGTH;
				break;
			}

			total = fragments;

			if ( total == 1 )
			{
				if ( Get32( fragment + 44 ) != declared - MBIM_COMMAND_HEADER )
				{
					host_error = MBIM_ERROR_LENGTH;
					break;
				}

				memcpy( buffer, fragment, declared );

				return ( declared );
			}

			expected = Get32( fragment + 44 );

			if ( ( expected > MBIM_LOGICAL_BUFFER - MBIM_COMMAND_HEADER ) || ( declared != session->Size ) ||
				( expected <= declared - MBIM_COMMAND_HEADER ) )
			{
				host_error = MBIM_ERROR_LENGTH;
				break;
			}

			remaining = expected - ( declared - MBIM_COMMAND_HEADER );
			capacity = session->Size - MBIM_FRAGMENT_HEADER;

			if ( total != 1 + ( remaining + capacity - 1 ) / capacity )
			{
				host_error = MBIM_ERROR_FRAGMENT_SEQUENCE;
				break;
			}

			expected += MBIM_COMMAND_HEADER;
			overhead = 0;
		}
		else
		{
			overhead = MBIM_FRAGMENT_HEADER;

			if ( ( next + 1 < total ) && ( declared != session->Size ) )
			{
				host_error = MBIM_ERROR_LENGTH;
				break;
			}
		}

		chunk = declared - overhead;

		if ( ( declared != actual ) || ( ! chunk ) || ( chunk > expected - length ) )
		{
			host_error = MBIM_ERROR_LENGTH;
			break;
		}

		memcpy( buffer + length, fragment + overhead, chunk );

		length += chunk;
		next++;

		last = Now( session );

		if ( next == total )
		{
			if ( length != expected )
			{
				host_error = MBIM_ERROR_LENGTH;
				break;
			}

			Put32( buffer + 4, length );

			Put32( buffer + 12, 1 );

			return ( length );
		}
	}

	if ( host_error || next )
	{
		SendHostError( session, transaction, host_error ? host_error : MBIM_ERROR_TIMEOUT_FRAGMENT );
	}

	return ( 0 );
}

// --

static void
SendHostError( struct Session *session, U32 transaction, U32 code )
{
	U8 error[16];

	Put32( error + 12, code );

	MBIM_Exchange( session, error, MBIM_HOST_ERROR, sizeof( error ), transaction );
}

// --

static BOOL
SendFragments( struct Session *session, const U8 *buffer, U16 size, U32 transaction )
{
	U8 *fragment;
	volatile U8 *secret;
	U32 offset;
	U32 capacity;
	U32 count;
	U32 index;
	U32 chunk;
	U32 wire;
	U32 remaining;
	U32 start;
	U32 last;
	BOOL sent;

	fragment = session->Fragment;
	offset = MBIM_FRAGMENT_HEADER;
	capacity = session->Size - MBIM_FRAGMENT_HEADER;
	count = ( size - offset + capacity - 1 ) / capacity;

	start = Now( session );

	last = start;

	for( index = 0; index < count; index++ )
	{
		remaining = TimeRemaining( session, start, MBIM_CONTROL_US, MBIM_CONTROL_US );

		if ( index )
		{
			remaining = TimeRemaining( session, last, MBIM_FRAGMENT_US, remaining );
		}

		if ( ! remaining )
		{
			if ( index )
			{
				SendHostError( session, transaction, MBIM_ERROR_CANCEL );
			}

			return ( FALSE );
		}

		chunk = size - offset;

		if ( chunk > capacity )
		{
			chunk = capacity;
		}

		wire = MBIM_FRAGMENT_HEADER + chunk;

		memcpy( fragment, buffer, 12 );

		Put32( fragment + 4, wire );

		Put32( fragment + 12, count );

		Put32( fragment + 16, index );

		memcpy( fragment + MBIM_FRAGMENT_HEADER, buffer + offset, chunk );

		sent = SendControl( session, fragment, wire, remaining );

		// A fragment can contain PIN1 digits.
		secret = fragment;

		while( wire )
		{
			*secret++ = 0;
			wire--;
		}

		if ( ! sent )
		{
			SendHostError( session, transaction, MBIM_ERROR_CANCEL );

			return ( FALSE );
		}

		last = Now( session );

		offset += chunk;
	}

	return ( TRUE );
}

// --

BOOL
MBIM_Exchange( struct Session *session, U8 *buffer, U32 type, U16 size, U32 transaction )
{
	Put32( buffer, type );

	Put32( buffer + 4, size );

	Put32( buffer + 8, transaction );

	if ( size <= session->Size )
	{
		return ( SendControl( session, buffer, size, MBIM_CONTROL_US ) );
	}

	if ( ( type != MBIM_COMMAND ) || ( session->Size < MBIM_CONTROL_MIN ) )
	{
		return ( FALSE );
	}

	return ( SendFragments( session, buffer, size, transaction ) );
}

// --
