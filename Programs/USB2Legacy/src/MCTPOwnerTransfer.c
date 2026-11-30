
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MCTPOwner.h"

// --

#define MCTP_RETRY_DELAY MCTP_MT4
#define MCTP_TX_REQUEST 1
#define MCTP_TX_NOTIFY 2
#define MCTP_TYPE_MASK 0x03
#define MCTP_INVALID_REPLY 0xff

// --

static void
Stage( struct MCTPLink *link, enum MCTPStage stage, U64 ready )
{
	link->Stage = stage;
	link->Ready = ready;
	link->Deadline = 0;
	link->RequestLength = 0;
	link->ReplyLength = 0;
	link->Attempt = 0;
}

// --

static void
ReadPacket( struct MCTPLink *link )
{
	struct USB2_IORequest *io;

	io = link->In->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = link->Rx;
	io->io_Length = sizeof( link->Rx );
	io->io_TimeOut = 0;
	io->io_AllowShortPackets = TRUE;
	link->Reading = TRUE;

	SendIO( (PTR) io );
}

// --

static void
SendPacket( struct MCTPLink *link, const U8 *data, U8 size, U8 kind )
{
	struct USB2_IORequest *io;

	memcpy( link->Tx, data, size );

	io = link->Out->IORequests[0];
	io->io_Command = CMD_WRITE;
	io->io_Data = link->Tx;
	io->io_Length = size;
	io->io_TimeOut = MCTP_MT3;
	link->TxKind = kind;

	SendIO( (PTR) io );
}

// --

static void
MatchReply( struct MCTPLink *link, const U8 *packet, U8 owner )
{
	U8 size;
	U8 command;
	U8 expected;

	size = packet[3];

	if ( ( ! link->Attempt ) || ( link->ReplyLength ) || ( size <= MCTP_CONTROL_HEADER ) ||
		( packet[5] != owner ) || ( packet[8] ) ||
		( ( packet[7] & ( MCTP_SINGLE | MCTP_TAG_OWNER | MCTP_TAG_MASK ) ) != ( MCTP_SINGLE | link->Tag ) ) ||
		( ( packet[9] & ( MCTP_REQUEST | MCTP_DATAGRAM | MCTP_INSTANCE_MASK ) ) != link->Instance ) ||
		( packet[10] != link->Request[10] ) || ( packet[6] == MCTP_BROADCAST ) ||
		( ( packet[6] ) && ( packet[6] < MCTP_EID_MIN ) ) )
	{
		return;
	}

	command = packet[10];
	expected = 1;

	if ( ! packet[11] )
	{
		switch ( command )
		{
			case MCTP_GET_UUID:
				expected += MCTP_UUID_SIZE;
				break;
			case MCTP_GET_EID:
			case MCTP_SET_EID:
				expected = 4;
				break;
		}
	}

	if ( size != MCTP_CONTROL_HEADER + expected )
	{
		link->ReplyLength = MCTP_INVALID_REPLY;

		return;
	}

	if ( ( expected == 4 ) &&
		( ( ( command == MCTP_GET_EID ) && ( ( packet[6] != packet[12] ) ||
			( ( link->Request[5] ) && ( packet[6] != link->Request[5] ) ) ) ) ||
		( ( command == MCTP_SET_EID ) && ( ! ( packet[12] & MCTP_ASSIGNMENT_STATUS ) ) &&
			( packet[6] != link->Request[12] ) ) ) )
	{
		return;
	}

	memcpy( link->Reply, packet + MCTP_CONTROL_HEADER, expected );

	link->ReplyLength = expected;
}

// --

static S32
Receive( struct MCTPLink *link, U8 owner )
{
	struct USB2_IORequest *io;

	const U8 *packet;
	U32 offset;
	U32 size;
	S32 error;

	io = link->In->IORequests[0];

	if ( ! CheckIO( (PTR) io ) )
	{
		return ( TRUE );
	}

	error = WaitIO( (PTR) io );

	link->Reading = FALSE;
	io->io_Data = NULL;
	size = io->io_Actual;

	if ( error )
	{
		return ( FALSE );
	}

	if ( ( size ) && ( Legacy_MCTPValidFrames( link->Rx, size ) ) )
	{
		for ( offset = 0; offset < size; offset += packet[3] )
		{
			packet = link->Rx + offset;

			if ( Legacy_MCTPIsNotify( packet, owner ) )
			{
				if ( ! link->NotifyPending )
				{
					Legacy_MCTPNotifyReply( link->Notify, packet, owner );

					link->NotifyPending = TRUE;
				}
			}
			else
			{
				MatchReply( link, packet, owner );
			}
		}
	}

	ReadPacket( link );

	return ( TRUE );
}

// --

static S32
FinishSend( struct MCTPLink *link, U64 now )
{
	struct USB2_IORequest *io;

	S32 error;
	U8 kind;

	if ( ! link->TxKind )
	{
		return ( TRUE );
	}

	io = link->Out->IORequests[0];

	if ( ! CheckIO( (PTR) io ) )
	{
		return ( TRUE );
	}

	error = WaitIO( (PTR) io );

	kind = link->TxKind;
	link->TxKind = 0;
	io->io_Data = NULL;

	if ( ( error ) || ( io->io_Actual != io->io_Length ) )
	{
		return ( FALSE );
	}

	if ( kind == MCTP_TX_REQUEST )
	{
		link->Deadline = now + MCTP_MT2;
	}
	else
	{
		if ( ( now >= link->NotifyUntil ) || ( link->Tx[5] != link->LastNotify[0] ) ||
			( link->Tx[7] != link->LastNotify[1] ) || ( link->Tx[9] != link->LastNotify[2] ) )
		{
			link->Notified = TRUE;
			link->LastNotify[0] = link->Tx[5];
			link->LastNotify[1] = link->Tx[7];
			link->LastNotify[2] = link->Tx[9];
		}

		link->NotifyUntil = now + MCTP_MT4;
	}

	return ( TRUE );
}

// --

static void
Select( struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
{
	U8 eid;

	if ( ! owner->CanAssign )
	{
		return;
	}

	eid = MCTP_Reserve( owner, link );

	if ( ! eid )
	{
		if ( ( ! link->Conflict ) && ( MCTP_Conflict( owner, link ) ) )
		{
			fprintf( stderr, "MCTP interface %lu has a conflicting EID %u.\n",
				(unsigned long) link->Identity.Number, (unsigned) link->Current );
			link->Conflict = TRUE;
		}

		Stage( link, MCTP_STAGE_SELECT, now + MCTP_RETRY_DELAY );

		return;
	}

	link->ConfirmAttempts = 0;

	if ( ( link->NeedSet ) || ( eid != link->Current ) )
	{
		Stage( link, MCTP_STAGE_ASSIGN, now );
	}
	else
	{
		Stage( link, MCTP_STAGE_VERIFY, now );
	}
}

// --

static void
Complete( struct MCTPOwner *owner, struct MCTPLink *link, U64 now, S32 timeout )
{
	S32 okay;

	okay = ( ! timeout ) && ( link->ReplyLength != MCTP_INVALID_REPLY ) && ( ! link->Reply[0] );

	if ( ( ! timeout ) && ( link->ReplyLength != MCTP_INVALID_REPLY ) )
	{
		link->InstanceExpires[link->Instance] = 0;
	}

	switch ( link->Stage )
	{
		case MCTP_STAGE_PREPARE:
			if ( okay )
			{
				link->Full = FALSE;

				Stage( link, MCTP_STAGE_DISCOVER, link->Deadline );

				return;
			}
			break;

		case MCTP_STAGE_DISCOVER:
			if ( ( okay ) || ( timeout ) )
			{
				link->NeedSet = okay;

				Stage( link, MCTP_STAGE_READ_ID, now );

				return;
			}
			break;

		case MCTP_STAGE_READ_ID:
			if ( okay )
			{
				link->Current = link->Reply[1];
				link->Static = ( ( link->Reply[2] & MCTP_TYPE_MASK ) == 1 ) ||
					( ( link->Reply[2] & MCTP_TYPE_MASK ) == 2 );
				link->Known = TRUE;

				if ( ( link->Current ) || ( link->NeedSet ) )
				{
					Stage( link, MCTP_STAGE_READ_UUID, now );

					return;
				}
			}
			break;

		case MCTP_STAGE_READ_UUID:
			if ( okay )
			{
				memcpy( link->Identity.UUID, link->Reply + 1, MCTP_UUID_SIZE );
			}

			Stage( link, MCTP_STAGE_SELECT, now );

			return;

		case MCTP_STAGE_ASSIGN:
			if ( ( okay ) && ( ! ( link->Reply[1] & MCTP_ASSIGNMENT_STATUS ) ) &&
				( link->Reply[2] == link->Assigned ) )
			{
				link->Current = link->Assigned;

				Stage( link, MCTP_STAGE_CONFIRM, now );

				return;
			}
			break;

		case MCTP_STAGE_CONFIRM:
			if ( timeout )
			{
				Stage( link, MCTP_STAGE_VERIFY, now );

				return;
			}

			if ( ( okay ) && ( ! link->ConfirmAttempts++ ) )
			{
				Stage( link, MCTP_STAGE_ASSIGN, now );

				return;
			}
			break;

		case MCTP_STAGE_VERIFY:
			if ( ( okay ) && ( link->Reply[1] == link->Assigned ) )
			{
				link->Current = link->Assigned;

				MCTP_ConfirmLease( owner, link, now );

				Stage( link, MCTP_STAGE_ONLINE, now );

				if ( ! MCTP_Conflict( owner, link ) )
				{
					link->Conflict = FALSE;

					printf( "MCTP %04X:%04X interface %lu confirmed EID %u.\n",
						(unsigned) link->Identity.Vendor, (unsigned) link->Identity.Product,
						(unsigned long) link->Identity.Number, (unsigned) link->Assigned );
				}

				return;
			}
			break;

		default:
			break;
	}

	Stage( link, MCTP_STAGE_RETRY, now + MCTP_RETRY_DELAY );
}

// --

static S32
StartRequest( struct MCTPLink *link, U8 owner, U64 now )
{
	U32 count;
	U8 command;
	U8 destination;

	destination = 0;

	switch ( link->Stage )
	{
		case MCTP_STAGE_PREPARE:
			command = MCTP_PREPARE;
			destination = MCTP_BROADCAST;
			break;
		case MCTP_STAGE_DISCOVER:
		case MCTP_STAGE_CONFIRM:
			command = MCTP_DISCOVER;
			destination = MCTP_BROADCAST;
			break;
		case MCTP_STAGE_READ_UUID:
			command = MCTP_GET_UUID;
			break;
		case MCTP_STAGE_ASSIGN:
			command = MCTP_SET_EID;
			break;
		case MCTP_STAGE_VERIFY:
			destination = link->Assigned;
			// Fall through.
		default:
			command = MCTP_GET_EID;
			break;
	}

	for ( count = 0; count <= MCTP_INSTANCE_MASK; count++ )
	{
		link->Instance = ( link->Instance + 1 ) & MCTP_INSTANCE_MASK;

		if ( now >= link->InstanceExpires[link->Instance] )
		{
			break;
		}
	}

	if ( count > MCTP_INSTANCE_MASK )
	{
		return ( FALSE );
	}

	link->Tag = ( link->Tag + 1 ) & MCTP_TAG_MASK;

	link->RequestLength = Legacy_MCTPRequest( link->Request, owner, command, destination,
		link->Assigned, link->Instance, link->Tag );

	return ( TRUE );
}

// --

S32
MCTP_PumpLink( struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
{
	U8 tries;

	if ( ! link->Reading )
	{
		ReadPacket( link );
	}

	if ( ( ! FinishSend( link, now ) ) || ( ! Receive( link, owner->EID ) ) )
	{
		return ( FALSE );
	}

	if ( link->TxKind )
	{
		return ( TRUE );
	}

	if ( link->NotifyPending )
	{
		link->NotifyPending = FALSE;

		SendPacket( link, link->Notify, sizeof( link->Notify ), MCTP_TX_NOTIFY );

		return ( TRUE );
	}

	if ( ( link->Notified ) && ( ! link->Attempt ) )
	{
		link->Notified = FALSE;

		if ( ( link->Stage != MCTP_STAGE_PREPARE ) && ( link->Stage != MCTP_STAGE_DISCOVER ) )
		{
			link->Known = FALSE;

			Stage( link, link->Full ? MCTP_STAGE_PREPARE : MCTP_STAGE_DISCOVER, link->Ready );
		}
	}

	if ( now < link->Ready )
	{
		return ( TRUE );
	}

	if ( link->Stage == MCTP_STAGE_ONLINE )
	{
		if ( ( owner->CanAssign ) && ( ! link->Static ) && ( MCTP_Conflict( owner, link ) ) )
		{
			Stage( link, MCTP_STAGE_SELECT, now );
		}

		return ( TRUE );
	}

	if ( link->Stage == MCTP_STAGE_SELECT )
	{
		Select( owner, link, now );

		return ( TRUE );
	}

	if ( link->Stage == MCTP_STAGE_RETRY )
	{
		Stage( link, link->Full ? MCTP_STAGE_PREPARE : MCTP_STAGE_DISCOVER, now );
	}

	if ( link->ReplyLength )
	{
		Complete( owner, link, now, FALSE );

		return ( TRUE );
	}

	if ( ( link->Deadline ) && ( now < link->Deadline ) )
	{
		return ( TRUE );
	}

	tries = ( link->Stage == MCTP_STAGE_CONFIRM ) ? 1 : MCTP_RETRIES + 1;

	if ( link->Attempt == tries )
	{
		Complete( owner, link, now, TRUE );

		return ( TRUE );
	}

	if ( ( link->Stage == MCTP_STAGE_ASSIGN ) && ( ! owner->CanAssign ) )
	{
		return ( TRUE );
	}

	if ( ( link->Stage == MCTP_STAGE_ASSIGN ) && ( ! MCTP_CanSet( owner, link ) ) )
	{
		Stage( link, MCTP_STAGE_SELECT, now );

		return ( TRUE );
	}

	if ( ( ! link->RequestLength ) && ( ! StartRequest( link, owner->EID, now ) ) )
	{
		return ( TRUE );
	}

	link->Attempt++;
	link->Deadline = 0;
	link->InstanceExpires[link->Instance] = now + MCTP_MT3 + MCTP_MT4;

	SendPacket( link, link->Request, link->RequestLength, MCTP_TX_REQUEST );

	return ( TRUE );
}

// --

static void
StopIO( struct USB2_IORequest *io )
{
	if ( ! CheckIO( (PTR) io ) )
	{
		AbortIO( (PTR) io );
	}

	WaitIO( (PTR) io );

	io->io_Data = NULL;
}

// --

void
MCTP_StopLink( struct MCTPLink *link )
{
	if ( link->TxKind )
	{
		StopIO( link->Out->IORequests[0] );

		link->TxKind = 0;
	}

	if ( link->Reading )
	{
		StopIO( link->In->IORequests[0] );

		link->Reading = FALSE;
	}
}

// --
