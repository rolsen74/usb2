
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DVB.h"
#include <proto/dos.h>
#include <time.h>

// --

#define DVB_RESOURCE_MANAGER 0x00010041U
#define DVB_VERSION_MASK 0x3fU
#define DVB_PROFILE_ENQUIRY 0x9f8010U
#define DVB_PROFILE_REPLY 0x9f8011U
#define DVB_PROFILE_CHANGE 0x9f8012U
#define DVB_PROFILE_TIMEOUT 15000000U
#define DVB_PROFILE_GRACE 2000000U
#define DVB_STATUS_OK 0x00
#define DVB_STATUS_UNKNOWN 0xf0
#define DVB_STATUS_UNAVAILABLE 0xf1
#define DVB_STATUS_VERSION 0xf2

struct DVBProfile
{
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	U8 *Buffer;
	U32 Capacity;
	U16 Session;
	S32 Open;
	S32 TransportOK;
	S32 Cancelled;
	S32 AwaitingProfile;
	S32 Announced;
	S32 HostProfileSent;
};

// --

static U64
Now( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, & time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 + 1 );
}

// --

static S32
Send( struct DVBProfile *profile, U8 *data, U32 size )
{
	profile->TransportOK = Legacy_DVBWrite( profile->Out, data, size );

	if ( ! profile->TransportOK )
	{
		fprintf( stderr, "DVB-CI command write failed.\n" );
	}

	return ( profile->TransportOK );
}

// --

static S32
Receive( struct DVBProfile *profile, struct DVBMessage *message, U64 deadline, S32 closing )
{
	struct USB2_IORequest *io;

	U64 now;
	U32 signals;
	S32 error;

	if ( ( ! closing ) && ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
	{
		profile->Cancelled = TRUE;

		return ( 0 );
	}

	now = Now();

	if ( ! now )
	{
		return ( -1 );
	}

	if ( now >= deadline )
	{
		return ( 0 );
	}

	io = profile->In->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = profile->Buffer;
	io->io_Length = profile->Capacity;
	io->io_TimeOut = deadline - now;
	io->io_AllowShortPackets = TRUE;

	SendIO( (PTR) io );

	while ( ( ! closing ) && ( ! CheckIO( (PTR) io ) ) )
	{
		signals = Wait( profile->In->MsgPortBit | SIGBREAKF_CTRL_C );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			profile->Cancelled = TRUE;

			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Host_Stall )
	{
		profile->TransportOK = USB2_EPRes_Destall( profile->In );
	}

	if ( ( ( ! closing ) && ( profile->Cancelled ) ) ||
		( ( error == USB2Err_Host_Timeout ) && ( ! io->io_Actual ) ) )
	{
		return ( 0 );
	}

	if ( error )
	{
		if ( error != USB2Err_Host_Stall )
		{
			profile->TransportOK = FALSE;
		}

		fprintf( stderr, "DVB-CI command read failed (USB error %ld).\n", (long) error );

		return ( -1 );
	}

	if ( ( ! io->io_Actual ) || ( io->io_Actual > LEGACY_LIMIT ) ||
		( ! Legacy_DVBDecode( profile->Buffer, io->io_Actual, message ) ) )
	{
		fprintf( stderr, "Malformed DVB-CI session message.\n" );

		return ( -1 );
	}

	return ( 1 );
}

// --

static S32
SendProfile( struct DVBProfile *profile, U32 tag )
{
	U8 data[12];
	U32 size;

	data[0] = DVB_SESSION;
	data[1] = 2;
	data[2] = profile->Session >> 8;
	data[3] = profile->Session;
	data[4] = tag >> 16;
	data[5] = tag >> 8;
	data[6] = tag;
	data[7] = 0;
	size = 8;

	if ( tag == DVB_PROFILE_REPLY )
	{
		data[7] = 4;
		data[8] = DVB_RESOURCE_MANAGER >> 24;
		data[9] = (U8) ( DVB_RESOURCE_MANAGER >> 16 );
		data[10] = (U8) ( DVB_RESOURCE_MANAGER >> 8 );
		data[11] = (U8) DVB_RESOURCE_MANAGER;
		size = sizeof( data );
	}

	return ( Send( profile, data, size ) );
}

// --

static S32
OpenSession( struct DVBProfile *profile, const U8 *body, S32 closing )
{
	U8 reply[9];
	U32 resource;
	U8 status;

	resource = ( (U32) body[0] << 24 ) | ( (U32) body[1] << 16 ) | ( (U32) body[2] << 8 ) | body[3];
	status = DVB_STATUS_UNKNOWN;

	if ( ( resource & ~DVB_VERSION_MASK ) == ( DVB_RESOURCE_MANAGER & ~DVB_VERSION_MASK ) )
	{
		if ( ( resource & DVB_VERSION_MASK ) > ( DVB_RESOURCE_MANAGER & DVB_VERSION_MASK ) )
		{
			status = DVB_STATUS_VERSION;
		}
		else
		{
			status = ( ( closing ) || ( profile->Open ) ) ? DVB_STATUS_UNAVAILABLE : DVB_STATUS_OK;
		}

		reply[3] = DVB_RESOURCE_MANAGER >> 24;
		reply[4] = (U8) ( DVB_RESOURCE_MANAGER >> 16 );
		reply[5] = (U8) ( DVB_RESOURCE_MANAGER >> 8 );
		reply[6] = (U8) DVB_RESOURCE_MANAGER;
	}
	else
	{
		memcpy( reply + 3, body, 4 );
	}

	reply[0] = DVB_OPEN_RESPONSE;
	reply[1] = 7;
	reply[2] = status;
	reply[7] = status ? 0 : profile->Session >> 8;
	reply[8] = status ? 0 : profile->Session;

	if ( status == DVB_STATUS_OK )
	{
		profile->Open = TRUE;
	}

	if ( ! Send( profile, reply, sizeof( reply ) ) )
	{
		return ( FALSE );
	}

	if ( status != DVB_STATUS_OK )
	{
		printf( "Rejected DVB-CI resource %08lX (status %02X).\n", (unsigned long) resource, (unsigned) status );

		return ( TRUE );
	}

	profile->AwaitingProfile = TRUE;

	return ( SendProfile( profile, DVB_PROFILE_ENQUIRY ) );
}

// --

static S32
ProfileMessage( struct DVBProfile *profile, const struct DVBMessage *message )
{
	const U8 *entry;

	U32 offset;
	U32 size;

	if ( ( ! profile->Open ) || ( message->Body[0] != ( profile->Session >> 8 ) ) ||
		( message->Body[1] != (U8) profile->Session ) )
	{
		return ( TRUE );
	}

	size = message->PayloadSize;

	switch ( message->APDU )
	{
		case DVB_PROFILE_ENQUIRY:
		{
			if ( size )
			{
				break;
			}

			if ( ! SendProfile( profile, DVB_PROFILE_REPLY ) )
			{
				return ( FALSE );
			}

			profile->HostProfileSent = ( profile->Announced ) && ( ! profile->AwaitingProfile );

			return ( TRUE );
		}
		case DVB_PROFILE_REPLY:
		{
			if ( ( size % 4 ) || ( ! profile->AwaitingProfile ) )
			{
				break;
			}

			printf( "DVB-CI module profile (%lu resources).\n", (unsigned long) ( size / 4 ) );

			for ( offset = 0; offset < size; offset += 4 )
			{
				entry = message->Payload + offset;

				printf( "  %02X%02X%02X%02X\n", (unsigned) entry[0], (unsigned) entry[1],
					(unsigned) entry[2], (unsigned) entry[3] );
			}

			profile->AwaitingProfile = FALSE;

			if ( ! SendProfile( profile, DVB_PROFILE_CHANGE ) )
			{
				return ( FALSE );
			}

			profile->Announced = TRUE;

			return ( TRUE );
		}
		case DVB_PROFILE_CHANGE:
		{
			if ( size )
			{
				break;
			}

			if ( profile->AwaitingProfile )
			{
				return ( TRUE );
			}

			profile->AwaitingProfile = TRUE;

			return ( SendProfile( profile, DVB_PROFILE_ENQUIRY ) );
		}
		default:
			break;
	}

	fprintf( stderr, "Unexpected DVB-CI Resource Manager APDU %06lX.\n", (unsigned long) message->APDU );

	return ( FALSE );
}

// --

static S32
AcknowledgeClose( struct DVBProfile *profile, const U8 *body )
{
	U8 reply[5];
	S32 matches;

	matches = ( profile->Open ) && ( body[0] == ( profile->Session >> 8 ) ) &&
		( body[1] == (U8) profile->Session );
	reply[0] = DVB_CLOSE_RESPONSE;
	reply[1] = 3;
	reply[2] = matches ? DVB_STATUS_OK : DVB_STATUS_UNKNOWN;
	reply[3] = body[0];
	reply[4] = body[1];

	if ( ! Send( profile, reply, sizeof( reply ) ) )
	{
		return ( FALSE );
	}

	if ( matches )
	{
		profile->Open = FALSE;
	}

	return ( TRUE );
}

// --

static S32
CloseSession( struct DVBProfile *profile )
{
	struct DVBMessage message;

	U8 request[4];
	U64 deadline;

	request[0] = DVB_CLOSE_REQUEST;
	request[1] = 2;
	request[2] = profile->Session >> 8;
	request[3] = profile->Session;

	if ( ! Send( profile, request, sizeof( request ) ) )
	{
		return ( FALSE );
	}

	deadline = Now();

	if ( ! deadline )
	{
		return ( FALSE );
	}

	deadline += LEGACY_TIMEOUT;

	while ( Receive( profile, & message, deadline, TRUE ) > 0 )
	{
		if ( ( message.Tag == DVB_CLOSE_RESPONSE ) && ( message.Body[1] == request[2] ) &&
			( message.Body[2] == request[3] ) )
		{
			if ( ( message.Body[0] == DVB_STATUS_OK ) || ( message.Body[0] == DVB_STATUS_UNKNOWN ) )
			{
				return ( TRUE );
			}

			fprintf( stderr, "DVB-CI close response had unexpected status %02X.\n", (unsigned) message.Body[0] );

			return ( FALSE );
		}

		if ( ( ( message.Tag == DVB_CLOSE_REQUEST ) && ( ! AcknowledgeClose( profile, message.Body ) ) ) ||
			( ( message.Tag == DVB_OPEN_REQUEST ) && ( ! OpenSession( profile, message.Body, TRUE ) ) ) )
		{
			break;
		}
	}

	return ( FALSE );
}

// --

static S32
Exchange( struct DVBProfile *profile )
{
	struct DVBMessage message;

	U64 deadline;
	U64 grace;
	S32 result;
	S32 received;
	S32 announced;

	deadline = Now();

	if ( ! deadline )
	{
		return ( FALSE );
	}

	profile->Session = 1 + deadline % 65535U;
	deadline += DVB_PROFILE_TIMEOUT;
	result = TRUE;
	received = 0;

	while ( ( result ) && ( ! profile->HostProfileSent ) )
	{
		received = Receive( profile, & message, deadline, FALSE );

		if ( received <= 0 )
		{
			break;
		}

		announced = profile->Announced;

		switch ( message.Tag )
		{
			case DVB_OPEN_REQUEST:
				result = OpenSession( profile, message.Body, FALSE );

				break;

			case DVB_SESSION:
				result = ProfileMessage( profile, & message );

				break;

			case DVB_CLOSE_REQUEST:
			{
				S32 was_open;

				was_open = profile->Open;

				result = AcknowledgeClose( profile, message.Body );

				if ( ( was_open ) && ( ! profile->Open ) )
				{
					if ( ! profile->Announced )
					{
						fprintf( stderr, "DVB-CI module closed the session before returning a profile.\n" );
					}

					return ( profile->Announced );
				}

				break;
			}

			default:
				result = TRUE;
				break;
		}

		// The module may ask for the host profile after Profile Change.
		if ( ( ! announced ) && ( profile->Announced ) )
		{
			grace = Now();

			if ( ( grace ) && ( grace + DVB_PROFILE_GRACE < deadline ) )
			{
				deadline = grace + DVB_PROFILE_GRACE;
			}
		}
	}

	result = ( result ) && ( received >= 0 ) && ( ! profile->Cancelled ) && ( profile->Announced );

	if ( ! result )
	{
		fprintf( stderr, "DVB-CI profile exchange did not complete.\n" );
	}

	if ( profile->Open )
	{
		if ( ( ! profile->TransportOK ) || ( ! CloseSession( profile ) ) )
		{
			fprintf( stderr, "DVB-CI session closure unconfirmed. Reconnect the module before retrying.\n" );

			return ( FALSE );
		}
	}

	return ( result );
}

// --

S32
Legacy_DVBProfile( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	struct DVBProfile profile;

	S32 result;

	memset( & profile, 0, sizeof( profile ) );

	result = FALSE;
	profile.TransportOK = TRUE;

	profile.In = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Inputs[0] );

	if ( ! profile.In )
	{
		goto bailout;
	}

	profile.Out = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Outputs[0] );

	if ( ( ! profile.Out ) || ( ! profile.In->EndPointMax ) )
	{
		goto bailout;
	}

	profile.Capacity = LEGACY_LIMIT + profile.In->EndPointMax;

	profile.Buffer = malloc( profile.Capacity );

	if ( profile.Buffer )
	{
		result = Exchange( & profile );
	}

bailout:

	free( profile.Buffer );

	if ( profile.Out )
	{
		USB2_EPRes_Release( profile.Out );
	}

	if ( profile.In )
	{
		USB2_EPRes_Release( profile.In );
	}

	return ( result );
}

// --
