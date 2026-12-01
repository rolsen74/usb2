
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
#define DVB_APPLICATION_INFO 0x00020041U
#define DVB_APPLICATION_ENQUIRY 0x9f8020U
#define DVB_APPLICATION_REPLY 0x9f8021U
#define DVB_CA_SUPPORT 0x00030041U
#define DVB_CA_ENQUIRY 0x9f8030U
#define DVB_CA_REPLY 0x9f8031U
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

struct DVBSession
{
	U16 Number;
	S32 Open;
	S32 Closing;
};

struct DVBProfile
{
	struct DVBSession Manager;
	struct DVBSession Application;
	struct DVBSession ConditionalAccess;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	enum DVBProfileMode Mode;
	U8 *Buffer;
	U32 Capacity;
	S32 ApplicationReceived;
	S32 CAReceived;
	S32 TransportOK;
	S32 Cancelled;
	S32 AwaitingProfile;
	S32 ProfileChangeSent;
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
SendObject( struct DVBProfile *profile, U16 session, U32 tag )
{
	U8 data[20];
	U32 size;

	data[0] = DVB_SESSION;
	data[1] = 2;
	data[2] = session >> 8;
	data[3] = session;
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
		size = 12;

		if ( profile->Mode != DVB_PROFILE_RESOURCES )
		{
			data[7] = 8;
			data[12] = DVB_APPLICATION_INFO >> 24;
			data[13] = (U8) ( DVB_APPLICATION_INFO >> 16 );
			data[14] = (U8) ( DVB_APPLICATION_INFO >> 8 );
			data[15] = (U8) DVB_APPLICATION_INFO;
			size = 16;
		}

		if ( profile->Mode == DVB_PROFILE_CA_INFO )
		{
			data[7] = 12;
			data[16] = DVB_CA_SUPPORT >> 24;
			data[17] = (U8) ( DVB_CA_SUPPORT >> 16 );
			data[18] = (U8) ( DVB_CA_SUPPORT >> 8 );
			data[19] = (U8) DVB_CA_SUPPORT;
			size = sizeof( data );
		}
	}

	return ( Send( profile, data, size ) );
}

// --

static S32
OpenSession( struct DVBProfile *profile, const U8 *body, S32 closing )
{
	struct DVBSession *session;

	U8 reply[9];
	U32 resource;
	U32 supported;
	U8 status;

	resource = ( (U32) body[0] << 24 ) | ( (U32) body[1] << 16 ) | ( (U32) body[2] << 8 ) | body[3];
	session = NULL;
	supported = resource;

	if ( ( resource & ~DVB_VERSION_MASK ) == ( DVB_RESOURCE_MANAGER & ~DVB_VERSION_MASK ) )
	{
		session = &profile->Manager;
		supported = DVB_RESOURCE_MANAGER;
	}
	else if ( ( profile->Mode != DVB_PROFILE_RESOURCES ) &&
		( ( resource & ~DVB_VERSION_MASK ) == ( DVB_APPLICATION_INFO & ~DVB_VERSION_MASK ) ) )
	{
		session = &profile->Application;
		supported = DVB_APPLICATION_INFO;
	}
	else if ( ( profile->Mode == DVB_PROFILE_CA_INFO ) &&
		( ( resource & ~DVB_VERSION_MASK ) == ( DVB_CA_SUPPORT & ~DVB_VERSION_MASK ) ) )
	{
		session = &profile->ConditionalAccess;
		supported = DVB_CA_SUPPORT;
	}

	status = DVB_STATUS_UNKNOWN;

	if ( session )
	{
		if ( ( resource & DVB_VERSION_MASK ) > ( supported & DVB_VERSION_MASK ) )
		{
			status = DVB_STATUS_VERSION;
		}
		else if ( ( closing ) || ( session->Open ) ||
			( ( session == &profile->Application ) && ( ! profile->ProfileChangeSent ) ) ||
			( ( session == &profile->ConditionalAccess ) && ( ! profile->ApplicationReceived ) ) ||
			( ( session == &profile->Manager ) && ( profile->ProfileChangeSent ) ) )
		{
			status = DVB_STATUS_UNAVAILABLE;
		}
		else
		{
			status = DVB_STATUS_OK;
		}
	}

	reply[0] = DVB_OPEN_RESPONSE;
	reply[1] = 7;
	reply[2] = status;
	reply[3] = supported >> 24;
	reply[4] = supported >> 16;
	reply[5] = supported >> 8;
	reply[6] = supported;
	reply[7] = status ? 0 : session->Number >> 8;
	reply[8] = status ? 0 : session->Number;

	if ( status == DVB_STATUS_OK )
	{
		session->Open = TRUE;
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

	if ( session == &profile->Application )
	{
		return ( SendObject( profile, session->Number, DVB_APPLICATION_ENQUIRY ) );
	}

	if ( session == &profile->ConditionalAccess )
	{
		return ( SendObject( profile, session->Number, DVB_CA_ENQUIRY ) );
	}

	profile->AwaitingProfile = TRUE;

	return ( SendObject( profile, session->Number, DVB_PROFILE_ENQUIRY ) );
}

// --

static U16
ReadBE16( const U8 *body )
{
	return ( ( (U16) body[0] << 8 ) | body[1] );
}

// --

static S32
ApplicationMessage( struct DVBProfile *profile, const struct DVBMessage *message )
{
	if ( ( ! profile->Application.Open ) || ( ReadBE16( message->Body ) != profile->Application.Number ) ||
		( message->APDU != DVB_APPLICATION_REPLY ) ||
		( ! Legacy_DVBApplicationInfo( message->Payload, message->PayloadSize ) ) )
	{
		fputs( "Invalid DVB-CI Application Info reply.\n", stderr );

		return ( FALSE );
	}

	profile->ApplicationReceived = TRUE;

	return ( TRUE );
}

// --

static S32
CAInfoMessage( struct DVBProfile *profile, const struct DVBMessage *message )
{
	U32 idx;

	if ( ( ! profile->ConditionalAccess.Open ) ||
		( ReadBE16( message->Body ) != profile->ConditionalAccess.Number ) ||
		( message->APDU != DVB_CA_REPLY ) || ( message->PayloadSize % 2 ) )
	{
		fputs( "Invalid DVB-CI Conditional Access Info reply.\n", stderr );

		return ( FALSE );
	}

	printf( "DVB-CI conditional access system IDs (%lu).\n", (unsigned long) ( message->PayloadSize / 2 ) );

	for ( idx = 0; idx < message->PayloadSize; idx += 2 )
	{
		printf( "  %04X\n", (unsigned) ReadBE16( message->Payload + idx ) );
	}

	profile->CAReceived = TRUE;

	return ( TRUE );
}

// --

static S32
ProfileMessage( struct DVBProfile *profile, const struct DVBMessage *message )
{
	const U8 *entry;

	U32 offset;
	U32 size;

	if ( ( ! profile->Manager.Open ) || ( ReadBE16( message->Body ) != profile->Manager.Number ) )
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

			if ( ! SendObject( profile, profile->Manager.Number, DVB_PROFILE_REPLY ) )
			{
				return ( FALSE );
			}

			profile->HostProfileSent = ( profile->ProfileChangeSent ) && ( ! profile->AwaitingProfile );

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

			if ( ! SendObject( profile, profile->Manager.Number, DVB_PROFILE_CHANGE ) )
			{
				return ( FALSE );
			}

			profile->ProfileChangeSent = TRUE;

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

			return ( SendObject( profile, profile->Manager.Number, DVB_PROFILE_ENQUIRY ) );
		}
		default:
			break;
	}

	fprintf( stderr, "Unexpected DVB-CI Resource Manager APDU %06lX.\n", (unsigned long) message->APDU );

	return ( FALSE );
}

// --

static struct DVBSession *
FindSession( struct DVBProfile *profile, U16 number )
{
	if ( number == profile->Manager.Number )
	{
		return ( &profile->Manager );
	}

	if ( number == profile->Application.Number )
	{
		return ( &profile->Application );
	}

	if ( number == profile->ConditionalAccess.Number )
	{
		return ( &profile->ConditionalAccess );
	}

	return ( NULL );
}

// --

static S32
AcknowledgeClose( struct DVBProfile *profile, const U8 *body )
{
	struct DVBSession *session;

	U8 reply[5];

	session = FindSession( profile, ReadBE16( body ) );

	if ( ( session ) && ( ! session->Open ) )
	{
		session = NULL;
	}

	reply[0] = DVB_CLOSE_RESPONSE;
	reply[1] = 3;
	reply[2] = session ? DVB_STATUS_OK : DVB_STATUS_UNKNOWN;
	reply[3] = body[0];
	reply[4] = body[1];

	if ( ! Send( profile, reply, sizeof( reply ) ) )
	{
		return ( FALSE );
	}

	if ( session )
	{
		session->Open = FALSE;
		session->Closing = FALSE;
	}

	return ( TRUE );
}

// --

static S32
PendingCloseReply( const struct DVBProfile *profile, const struct DVBSession *session )
{
	// A later close can drain replies already in flight if it still needs to run.
	if ( ( ( session == &profile->ConditionalAccess ) && ( profile->Application.Open ) ) ||
		( ( session != &profile->Manager ) && ( profile->Manager.Open ) ) )
	{
		return ( FALSE );
	}

	return ( ( ( profile->Application.Open ) && ( profile->Application.Closing ) ) ||
		( ( profile->ConditionalAccess.Open ) && ( profile->ConditionalAccess.Closing ) ) );
}

// --

static void
CloseSession( struct DVBProfile *profile, struct DVBSession *session )
{
	struct DVBMessage message;
	struct DVBSession *reply;

	U8 request[4];
	U16 number;
	U64 deadline;

	request[0] = DVB_CLOSE_REQUEST;
	request[1] = 2;
	request[2] = session->Number >> 8;
	request[3] = session->Number;

	if ( ! Send( profile, request, sizeof( request ) ) )
	{
		return;
	}

	session->Closing = TRUE;

	deadline = Now();

	if ( ! deadline )
	{
		return;
	}

	deadline += LEGACY_TIMEOUT;

	while ( Receive( profile, &message, deadline, TRUE ) > 0 )
	{
		if ( message.Tag == DVB_CLOSE_RESPONSE )
		{
			number = ReadBE16( message.Body + 1 );

			reply = FindSession( profile, number );

			if ( ( reply ) && ( reply->Closing ) )
			{
				reply->Closing = FALSE;

				if ( ( message.Body[0] == DVB_STATUS_OK ) || ( message.Body[0] == DVB_STATUS_UNKNOWN ) )
				{
					reply->Open = FALSE;
				}
				else
				{
					fprintf( stderr, "DVB-CI close response had unexpected status %02X.\n", (unsigned) message.Body[0] );
				}
			}
		}
		else if ( ( ( message.Tag == DVB_CLOSE_REQUEST ) && ( ! AcknowledgeClose( profile, message.Body ) ) ) ||
			( ( message.Tag == DVB_OPEN_REQUEST ) && ( ! OpenSession( profile, message.Body, TRUE ) ) ) )
		{
			break;
		}
		else if ( ( message.Tag == DVB_SESSION ) && ( profile->Manager.Open ) && ( ! profile->Manager.Closing ) &&
			( ReadBE16( message.Body ) == profile->Manager.Number ) &&
			( message.APDU == DVB_PROFILE_ENQUIRY ) && ( ! message.PayloadSize ) )
		{
			if ( ! SendObject( profile, profile->Manager.Number, DVB_PROFILE_REPLY ) )
			{
				break;
			}
		}

		if ( ( ! session->Closing ) && ( ! PendingCloseReply( profile, session ) ) )
		{
			break;
		}
	}
}

// --

static S32
ReceivedResult( const struct DVBProfile *profile )
{
	if ( profile->Mode == DVB_PROFILE_CA_INFO )
	{
		return ( profile->CAReceived );
	}

	if ( profile->Mode == DVB_PROFILE_APPLICATION )
	{
		return ( profile->ApplicationReceived );
	}

	return ( profile->HostProfileSent );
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
	S32 profile_change_sent;
	S32 manager_close;
	S32 application_close;
	S32 ca_close;
	U16 number;

	deadline = Now();

	if ( ! deadline )
	{
		return ( FALSE );
	}

	profile->Manager.Number = 1 + deadline % 65535U;
	profile->Application.Number = 1 + profile->Manager.Number % 65535U;
	profile->ConditionalAccess.Number = 1 + profile->Application.Number % 65535U;
	deadline += DVB_PROFILE_TIMEOUT;
	result = TRUE;
	received = 0;

	while ( ( result ) && ( ! ReceivedResult( profile ) ) )
	{
		received = Receive( profile, & message, deadline, FALSE );

		if ( received <= 0 )
		{
			break;
		}

		profile_change_sent = profile->ProfileChangeSent;

		switch ( message.Tag )
		{
			case DVB_OPEN_REQUEST:
				result = OpenSession( profile, message.Body, FALSE );

				break;

			case DVB_SESSION:
			{
				number = ReadBE16( message.Body );

				if ( ( profile->Mode == DVB_PROFILE_CA_INFO ) &&
					( ( message.APDU == DVB_CA_REPLY ) || ( number == profile->ConditionalAccess.Number ) ) )
				{
					result = CAInfoMessage( profile, &message );
				}
				else if ( ( profile->Mode != DVB_PROFILE_RESOURCES ) &&
					( ( message.APDU == DVB_APPLICATION_REPLY ) || ( number == profile->Application.Number ) ) )
				{
					result = ApplicationMessage( profile, &message );
				}
				else
				{
					result = ProfileMessage( profile, &message );
				}

				break;
			}

			case DVB_CLOSE_REQUEST:
			{
				number = ReadBE16( message.Body );
				manager_close = ( profile->Manager.Open ) && ( number == profile->Manager.Number );
				application_close = ( profile->Application.Open ) && ( number == profile->Application.Number );
				ca_close = ( profile->ConditionalAccess.Open ) && ( number == profile->ConditionalAccess.Number );

				result = AcknowledgeClose( profile, message.Body );

				if ( ( manager_close ) && ( ! profile->ProfileChangeSent ) )
				{
					fputs( "DVB-CI module closed the Resource Manager session before returning a profile.\n", stderr );

					result = FALSE;
				}

				if ( ( application_close ) && ( ! profile->ApplicationReceived ) )
				{
					fputs( "DVB-CI module closed the Application Information session before replying.\n", stderr );

					result = FALSE;
				}

				if ( ca_close )
				{
					fputs( "DVB-CI module closed the Conditional Access Support session before replying.\n", stderr );

					result = FALSE;
				}

				if ( ( manager_close ) && ( profile->Mode == DVB_PROFILE_RESOURCES ) )
				{
					goto complete;
				}

				break;
			}

			default:
				result = TRUE;
				break;
		}

		// The module may ask for the host profile after Profile Change.
		if ( ( profile->Mode == DVB_PROFILE_RESOURCES ) && ( ! profile_change_sent ) && ( profile->ProfileChangeSent ) )
		{
			grace = Now();

			if ( ( grace ) && ( grace + DVB_PROFILE_GRACE < deadline ) )
			{
				deadline = grace + DVB_PROFILE_GRACE;
			}
		}
	}

complete:

	result = ( result ) && ( received >= 0 ) && ( ! profile->Cancelled ) &&
		( ( ReceivedResult( profile ) ) ||
			( ( profile->Mode == DVB_PROFILE_RESOURCES ) && ( profile->ProfileChangeSent ) ) );

	if ( ! result )
	{
		fprintf( stderr, "DVB-CI %s exchange did not complete.\n",
			profile->Mode == DVB_PROFILE_CA_INFO ? "Conditional Access Info" :
			profile->Mode == DVB_PROFILE_APPLICATION ? "Application Information" : "profile" );
	}

	if ( ( profile->ConditionalAccess.Open ) && ( profile->TransportOK ) )
	{
		CloseSession( profile, &profile->ConditionalAccess );
	}

	if ( ( profile->Application.Open ) && ( profile->TransportOK ) )
	{
		CloseSession( profile, &profile->Application );
	}

	if ( ( profile->Manager.Open ) && ( profile->TransportOK ) )
	{
		CloseSession( profile, &profile->Manager );
	}

	if ( ( profile->ConditionalAccess.Open ) || ( profile->Application.Open ) || ( profile->Manager.Open ) )
	{
		fprintf( stderr, "DVB-CI session closure unconfirmed. Reconnect the module before retrying.\n" );

		return ( FALSE );
	}

	return ( result );
}

// --

S32
Legacy_DVBProfile( struct USB2_Register *reg, const struct LegacyTarget *target, enum DVBProfileMode mode )
{
	struct DVBProfile profile;

	S32 result;

	memset( & profile, 0, sizeof( profile ) );

	result = FALSE;
	profile.TransportOK = TRUE;
	profile.Mode = mode;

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
