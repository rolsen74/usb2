
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"

// --

U16
MBIM_ControlSize( struct USB2_Interface *ifc, BOOL native_only )
{
	U8 *buffer;
	U8 *desc;
	U32 size;
	U16 limit;
	BOOL active;

	if ( ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) ) ||
		( size < 9 ) || ( size > 65535 ) )
	{
		return ( 0 );
	}

	buffer = AllocVecTags( size, TAG_END );

	if ( ! buffer )
	{
		return ( 0 );
	}

	limit = 0;
	active = FALSE;

	if ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigDesc, buffer, size ) == size )
	{
		for( desc = buffer; ( size >= 2 ) && ( desc[0] >= 2 ) && ( desc[0] <= size ); desc += desc[0] )
		{
			if ( ( desc[1] == DSCTYPE_Interface ) && ( desc[0] >= 9 ) )
			{
				active = ( desc[2] == ifc->IFC_Num ) && ( desc[5] == USBCLASS_CDC_Control ) &&
					( desc[6] == MBIM_SUBCLASS ) && ( ! desc[7] ) && ( ( ! native_only ) || ( ! desc[3] ) );
			}
			else if ( ( active ) && ( desc[0] >= 12 ) && ( desc[1] == 0x24 ) && ( desc[2] == 0x1b ) )
			{
				limit = desc[5] | ( (U16) desc[6] << 8 );
				break;
			}

			size -= desc[0];
		}
	}

	FreeVec( buffer );

	return ( ( limit > MBIM_CONTROL_MAX ) ? MBIM_CONTROL_MAX : limit );
}

// --

#define MBIM_FRAGMENT_HEADER 20U
#define MBIM_RESPONSE_US 12000000U
#define MBIM_SCAN_US 240000000U
#define MBIM_NOTIFY_US 2000000U
#define MBIM_CONTROL_US 3000000U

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
Control( struct Session *session, U8 *data, U16 size, BOOL read, U32 timeout )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	S32 error;

	resource = session->Registration->Res_Control;
	io = resource->IORequests[0];
	setup = resource->SetupData;
	setup->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = read ? 1 : 0;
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

	const U8 *notify;
	U8 *fragment;
	U32 actual;
	U32 declared;
	U32 remaining;
	U32 start;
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

	io = session->Notify->IORequests[0];
	notify = session->Notify->Buffers[0];
	fragment = session->Fragment;
	total = 0;
	next = 0;
	length = 0;
	expected = 0;
	timeout = scan ? MBIM_SCAN_US : MBIM_RESPONSE_US;
	notify_limit = scan ? timeout : MBIM_NOTIFY_US;

	start = Now( session );

	for( ;; )
	{
		remaining = TimeRemaining( session, start, timeout, notify_limit );

		if ( ! remaining )
		{
			break;
		}

		io->io_Command = CMD_READ;
		io->io_Data = session->Notify->Buffers[0];
		io->io_Length = session->Notify->EndPointMax;

		if ( TimedIO( session, io, remaining ) )
		{
			break;
		}

		if ( ( io->io_Actual < 8 ) || ( notify[0] != 0xa1 ) || ( notify[1] != 1 ) ||
			( notify[4] != session->Interface ) || ( notify[5] ) )
		{
			continue;
		}

		remaining = TimeRemaining( session, start, timeout, MBIM_CONTROL_US );

		if ( ! remaining )
		{
			break;
		}

		actual = Control( session, fragment, session->Size, TRUE, remaining );

		if ( ( actual < 12 ) || ( ! TimeRemaining( session, start, timeout, timeout ) ) )
		{
			break;
		}

		if ( Get32( fragment + 8 ) != transaction )
		{
			continue;
		}

		if ( Get32( fragment ) == MBIM_FUNCTION_ERROR )
		{
			break;
		}

		if ( Get32( fragment ) != type )
		{
			continue;
		}

		declared = Get32( fragment + 4 );

		if ( ( declared < 12 ) || ( declared > actual ) )
		{
			break;
		}

		if ( type != MBIM_COMMAND_DONE )
		{
			memcpy( buffer, fragment, declared );

			return ( declared );
		}

		if ( declared < MBIM_FRAGMENT_HEADER )
		{
			break;
		}

		fragments = Get32( fragment + 12 );

		if ( ( ! fragments ) || ( Get32( fragment + 16 ) != next ) || ( ( next ) && ( fragments != total ) ) )
		{
			break;
		}

		if ( ! next )
		{
			if ( declared < MBIM_COMMAND_HEADER )
			{
				break;
			}

			total = fragments;

			if ( total == 1 )
			{
				memcpy( buffer, fragment, declared );

				return ( declared );
			}

			expected = Get32( fragment + 44 );

			if ( ( expected > MBIM_LOGICAL_BUFFER - MBIM_COMMAND_HEADER ) || ( declared != session->Size ) ||
				( expected <= declared - MBIM_COMMAND_HEADER ) )
			{
				break;
			}

			remaining = expected - ( declared - MBIM_COMMAND_HEADER );
			capacity = session->Size - MBIM_FRAGMENT_HEADER;

			if ( total != 1 + ( remaining + capacity - 1 ) / capacity )
			{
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
				break;
			}
		}

		chunk = declared - overhead;

		if ( ( declared != actual ) || ( ! chunk ) || ( chunk > expected - length ) )
		{
			break;
		}

		memcpy( buffer + length, fragment + overhead, chunk );

		length += chunk;
		next++;

		if ( next == total )
		{
			if ( length != expected )
			{
				break;
			}

			Put32( buffer + 4, length );

			Put32( buffer + 12, 1 );

			return ( length );
		}
	}

	return ( 0 );
}

// --

BOOL
MBIM_Exchange( struct Session *session, U8 *buffer, U32 type, U16 size, U32 transaction )
{
	Put32( buffer, type );

	Put32( buffer + 4, size );

	Put32( buffer + 8, transaction );

	return ( Control( session, buffer, size, FALSE, MBIM_CONTROL_US ) == size );
}

// --
