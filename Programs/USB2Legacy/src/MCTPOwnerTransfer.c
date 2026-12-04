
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
#define MCTP_TX_RESPONSE 2
#define MCTP_TX_MESSAGE 3
#define MCTP_TX_FORWARD 4
#define MCTP_PROBE_INTERVAL 30000000U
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
	io->io_Length = link->Spanning ? sizeof( link->Rx ) : MCTP_USB_PACKET;
	io->io_TimeOut = 0;
	io->io_AllowShortPackets = TRUE;
	link->Reading = TRUE;

	SendIO( (PTR) io );
}

// --

static void
SendPacket( struct MCTPLink *link, const U8 *data, U32 size, U8 kind )
{
	struct USB2_IORequest *io;

	if ( data != link->Tx )
	{
		memcpy( link->Tx, data, size );
	}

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
MatchReply( struct MCTPLink *link, const U8 *packet, U32 size, U8 owner )
{
	U8 command;
	U8 expected;

	if ( ( ! link->Attempt ) || ( link->ReplyLength ) || ( size <= MCTP_CONTROL_HEADER ) ||
		( size > MCTP_USB_HEADER + 4 + 64 ) ||
		( packet[5] != owner ) || ( packet[8] ) ||
		( ( packet[7] & ( MCTP_SINGLE | MCTP_TAG_OWNER | MCTP_TAG_MASK ) ) != ( MCTP_SINGLE | link->Tag ) ) ||
		( ( packet[9] & ( MCTP_REQUEST | MCTP_DATAGRAM | MCTP_INSTANCE_MASK ) ) != link->Instance ) ||
		( packet[10] != link->Request[10] ) || ( packet[6] == MCTP_BROADCAST ) ||
		( ( ( packet[10] == MCTP_ALLOCATE_EIDS ) || ( packet[10] == MCTP_UPDATE_ROUTES ) ) &&
			( packet[6] != link->Request[5] ) ) ||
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
			case MCTP_ALLOCATE_EIDS:
				expected = 4;
				break;
		}
	}

	if ( ( ! packet[11] ) && ( size != MCTP_CONTROL_HEADER + expected ) )
	{
		link->ReplyLength = MCTP_INVALID_REPLY;

		return;
	}

	if ( ( expected == 4 ) &&
		( ( ( command == MCTP_GET_EID ) && ( ( packet[6] != packet[12] ) ||
			( ( link->Request[5] ) && ( packet[6] != link->Request[5] ) ) ) ) ||
		( ( command == MCTP_SET_EID ) && ( ! ( packet[12] & MCTP_ASSIGNMENT_STATUS ) ) &&
			( packet[6] != link->Request[12] ) && ( packet[6] != link->Request[5] ) ) ) )
	{
		return;
	}

	memcpy( link->Reply, packet + MCTP_CONTROL_HEADER, expected );

	link->ReplyLength = expected;
}

// --

static const U8 *
NextFrame( struct MCTPLink *link, U32 *size )
{
	U32 wanted;
	U32 available;
	U32 count;
	S32 legacy;

	if ( ! link->Spanning )
	{
		*size = Legacy_MCTPFrameLength( link->Rx + link->RxOffset, link->LegacyFrame );
		link->RxOffset += *size;

		return ( link->Rx + link->RxOffset - *size );
	}

	while ( link->RxOffset < link->RxSize )
	{
		wanted = link->FrameSize ? link->FrameSize : MCTP_USB_HEADER;
		available = link->RxSize - link->RxOffset;
		count = wanted - link->FrameUsed;

		if ( count > available )
		{
			count = available;
		}

		memcpy( link->Frame + link->FrameUsed, link->Rx + link->RxOffset, count );

		link->RxOffset += count;
		link->FrameUsed += count;

		if ( link->FrameUsed < wanted )
		{
			break;
		}

		if ( ! link->FrameSize )
		{
			link->FrameSize = Legacy_MCTPFrameLength( link->Frame, FALSE );

			if ( ( link->FrameSize < MCTP_USB_HEADER + 5 ) || ( link->FrameSize > sizeof( link->Frame ) ) )
			{
				link->Drain = TRUE;
				link->RxOffset = link->RxSize;
				break;
			}

			continue;
		}

		*size = link->FrameSize;
		link->FrameSize = 0;
		link->FrameUsed = 0;

		if ( ( ! Legacy_MCTPValidFrames( link->Frame, *size, TRUE, &legacy ) ) ||
			( ( link->Aggregate ) && ( link->Frame[5] != link->Destination ) ) )
		{
			link->Drain = TRUE;
			link->RxOffset = link->RxSize;
			break;
		}

		link->Aggregate = TRUE;
		link->Destination = link->Frame[5];

		return ( link->Frame );
	}

	return ( NULL );
}

// --

static S32
Receive( struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
{
	struct USB2_IORequest *io;

	const U8 *packet;
	U32 size;
	U32 length;
	U8 old_eid;
	U8 old_peer;
	S32 legacy;
	S32 error;

	if ( link->Reading )
	{
		io = link->In->IORequests[0];

		if ( ! CheckIO( (PTR) io ) )
		{
			return ( TRUE );
		}

		error = WaitIO( (PTR) io );

		link->Reading = FALSE;
		io->io_Data = NULL;
		size = io->io_Actual;

		if ( ( error ) || ( size > io->io_Length ) )
		{
			return ( FALSE );
		}

		if ( link->Spanning )
		{
			link->RxMore = size == sizeof( link->Rx );

			if ( ! link->Drain )
			{
				link->RxSize = size;
			}
		}
		else if ( ( size ) && ( Legacy_MCTPValidFrames( link->Rx, size, FALSE, &legacy ) ) )
		{
			link->RxSize = size;
			link->LegacyFrame = legacy;
		}
	}

	while ( ( link->RxOffset < link->RxSize ) && ( ! link->ResponseLength ) )
	{
		packet = NextFrame( link, &length );

		if ( ! packet )
		{
			break;
		}

		if ( ( owner->ClientOwner ) && ( packet[5] == owner->EID ) && ( owner->EID ) &&
			( MCTP_FindRoute( owner, packet[6] ) == link ) &&
			( ( ! ( packet[7] & 0x80 ) ) || ( packet[8] & 127 ) ) )
		{
			MCTP_ReceiveMessage( link, packet, length, now );
		}
		else if ( ( owner->Bridge ) && ( packet[5] >= MCTP_EID_MIN ) &&
			( packet[5] != owner->EID ) && ( packet[5] != MCTP_BROADCAST ) )
		{
			MCTP_Forward( owner, link, packet, length, now );
		}
		else if ( ( length >= MCTP_CONTROL_HEADER ) && ( packet[9] & MCTP_REQUEST ) )
		{
			if ( ( ! owner->Passive ) && ( packet[6] ) &&
				( ( packet[10] == MCTP_RESOLVE_EID ) || ( packet[10] == MCTP_GET_ROUTING_TABLE ) ||
					( packet[10] == MCTP_QUERY_HOP ) ) &&
				( MCTP_FindRoute( owner, packet[6] ) != link ) )
			{
				continue;
			}

			old_eid = owner->EID;
			old_peer = owner->Peer;

			link->ResponseLength = MCTP_Respond( owner, link, packet, length, link->Response );

			if ( ( old_eid != owner->EID ) || ( old_peer != owner->Peer ) )
			{
				MCTP_ClientDone( owner, USB2MCTP_TransferFailed, now );

				link->MessageUsed = 0;
				link->MessageComplete = FALSE;
				link->ClientReplyUntil = 0;

				memset( link->TagUntil, 0, sizeof( link->TagUntil ) );
			}
		}
		else
		{
			MatchReply( link, packet, length, owner->EID );
		}
	}

	if ( link->RxOffset == link->RxSize )
	{
		link->RxOffset = 0;
		link->RxSize = 0;

		if ( ! link->RxMore )
		{
			link->Aggregate = FALSE;
			link->FrameSize = 0;
			link->FrameUsed = 0;
			link->Drain = FALSE;
		}

		ReadPacket( link );
	}

	return ( TRUE );
}

// --

static S32
FinishSend( struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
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

	if ( ( link->Spanning ) && ( io->io_Length ) && ( link->Out->EndPointMax ) &&
		( ! ( io->io_Length % link->Out->EndPointMax ) ) )
	{
		SendPacket( link, link->Tx, 0, kind );

		return ( TRUE );
	}

	if ( kind == MCTP_TX_MESSAGE )
	{
		if ( owner->ClientLink == link )
		{
			if ( owner->ClientOffset == owner->ClientSend->Length )
			{
				MCTP_ClientDone( owner, USB2MCTP_Okay, now );
			}
			else
			{
				owner->ClientDeadline = now + MCTP_MT3;
			}
		}
	}
	else if ( kind == MCTP_TX_REQUEST )
	{
		link->Deadline = now + MCTP_MT2;
	}
	else if ( ( kind == MCTP_TX_RESPONSE ) && ( link->Tx[10] == MCTP_RECOVER ) && ( ! link->Tx[11] ) )
	{
		if ( owner->ClientLink == link )
		{
			MCTP_ClientDone( owner, USB2MCTP_TransferFailed, now );
		}

		link->MessageUsed = 0;
		link->MessageComplete = FALSE;
		link->RxOffset = link->RxSize;
		link->FrameUsed = 0;
		link->FrameSize = 0;
		link->Drain = link->RxMore;

		memset( link->TagUntil, 0, sizeof( link->TagUntil ) );
	}

	else if ( ( kind == MCTP_TX_RESPONSE ) && ( link->Tx[10] == MCTP_NOTIFY ) && ( ! link->Tx[11] ) )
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
				link->EIDType = link->Reply[2] & MCTP_TYPE_MASK;
				link->PeerBridge = ( link->Reply[2] & 0x30 ) == 0x10;
				link->Static = link->EIDType == 2;

				if ( link->Static )
				{
					link->StaticEID = link->Current;
				}

				link->ReclaimAt = 0;
				link->ProbeMisses = 0;
				link->Quarantined = FALSE;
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
				link->PoolRequest = ( link->Reply[1] & 3 ) ? link->Reply[3] : 0;
				link->PoolQuery = ( link->Reply[1] & 3 ) == 2;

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

			break;

		case MCTP_STAGE_VERIFY:
		case MCTP_STAGE_PROBE:
			if ( ( okay ) && ( link->Reply[1] == link->Assigned ) && ( ! MCTP_Conflict( owner, link ) ) )
			{
				link->Known = TRUE;
				link->Quarantined = FALSE;
				link->ReclaimAt = 0;
				link->ProbeMisses = 0;
				link->Current = link->Assigned;
				link->ProbeAt = now + MCTP_PROBE_INTERVAL;

				if ( link->Stage == MCTP_STAGE_VERIFY )
				{
					MCTP_ConfirmLease( owner, link, now );

					link->Conflict = FALSE;

					printf( "MCTP %04X:%04X interface %lu confirmed EID %u.\n",
						(unsigned) link->Identity.Vendor, (unsigned) link->Identity.Product,
						(unsigned long) link->Identity.Number, (unsigned) link->Assigned );
				}

				if ( ( owner->Bridge ) && ( link->PeerBridge ) && ( link->PoolRequest ) &&
					( ! link->PoolActive ) && ( MCTP_ReservePool( owner, link, link->PoolRequest ) ) )
				{
					Stage( link, MCTP_STAGE_ALLOCATE, now );

					return;
				}

				Stage( link, MCTP_STAGE_ONLINE, now );

				return;
			}

			link->Known = FALSE;
			link->PoolActive = FALSE;
			link->ForwardCount = 0;

			if ( ( link->Stage == MCTP_STAGE_PROBE ) && ( timeout ) )
			{
				link->Quarantined = TRUE;

				if ( ! link->ReclaimAt )
				{
					link->ReclaimAt = now + 5000000U;
				}
				else if ( ++link->ProbeMisses == 3 )
				{
					MCTP_ReclaimLink( owner, link, now );

					link->ReclaimAt = 0;
					link->ProbeMisses = 0;
					break;
				}

				Stage( link, MCTP_STAGE_PROBE, link->ProbeMisses ? now + 2500000U : link->ReclaimAt );

				return;
			}
			break;

		case MCTP_STAGE_ALLOCATE:
			link->PoolActive = ( okay ) && ( ! ( link->Reply[1] & 3 ) ) &&
				( link->Reply[2] == link->PoolCount ) && ( link->Reply[3] == link->PoolFirst );

			if ( ! link->PoolActive )
			{
				link->PoolQuery = ! ( ( okay ) && ( ! link->Reply[2] ) );

				fputs( "MCTP downstream EID pool could not be verified.\n", stderr );
			}

			Stage( link, MCTP_STAGE_ONLINE, now );

			return;

		case MCTP_STAGE_UPDATE:
			link->RouteCursor = okay ? link->RouteNext : 0;
			link->RouteAt = link->RouteCursor ? now : now + MCTP_PROBE_INTERVAL;

			Stage( link, MCTP_STAGE_ONLINE, now );

			return;

		default:
			break;
	}

	link->Quarantined = ! link->Known;

	Stage( link, MCTP_STAGE_RETRY, now + MCTP_RETRY_DELAY );
}

// --

static S32
StartRequest( const struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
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
		case MCTP_STAGE_UPDATE:
			command = MCTP_UPDATE_ROUTES;
			destination = link->Assigned;
			break;
		case MCTP_STAGE_ALLOCATE:
			command = MCTP_ALLOCATE_EIDS;
			destination = link->Assigned;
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

	for ( count = 0; count <= MCTP_TAG_MASK; count++ )
	{
		link->Tag = ( link->Tag + 1 ) & MCTP_TAG_MASK;

		if ( now >= link->TagUntil[link->Tag] )
		{
			break;
		}
	}

	if ( count > MCTP_TAG_MASK )
	{
		return ( FALSE );
	}

	link->RequestLength = Legacy_MCTPRequest( link->Request, owner->EID, command, destination,
		link->Assigned, link->Instance, link->Tag );

	if ( command == MCTP_UPDATE_ROUTES )
	{
		link->RequestLength = MCTP_BuildRouteUpdate( owner, link, link->Request );

		if ( ! link->RequestLength )
		{
			link->RouteCursor = 0;
			link->RouteAt = now + MCTP_PROBE_INTERVAL;

			Stage( link, MCTP_STAGE_ONLINE, now );

			return ( FALSE );
		}
	}

	if ( command == MCTP_ALLOCATE_EIDS )
	{
		link->Request[11] = link->PoolQuery ? 2 : 0;
		link->Request[12] = link->PoolCount;
		link->Request[13] = link->PoolFirst;
		link->RequestLength += 3;

		Legacy_MCTPFrameHeader( link->Request, link->RequestLength );
	}

	return ( TRUE );
}

// --

static void
SendData( struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
{
	struct MCTPLink *source;

	const U8 *packet;
	U32 size;
	U32 frame;
	U8 slot;
	U8 destination;

	if ( ( owner->ClientLink == link ) && ( ( link->PreferClient ) || ( ! link->ForwardCount ) ) )
	{
		if ( MCTP_FindRoute( owner, owner->ClientSend->EID ) != link )
		{
			MCTP_ClientDone( owner, USB2MCTP_NoRoute, now );
		}
		else
		{
			size = MCTP_ClientPacket( owner, link->Tx );
			link->PreferClient = FALSE;

			SendPacket( link, link->Tx, size, MCTP_TX_MESSAGE );

			return;
		}
	}

	size = 0;
	destination = 0;

	while ( link->ForwardCount )
	{
		slot = link->ForwardRead;
		packet = link->Forward[slot];
		frame = packet[3];

		if ( ( size ) && ( ( packet[5] != destination ) || ( frame > sizeof( link->Tx ) - size ) ) )
		{
			break;
		}

		link->ForwardRead = ( slot + 1 ) % MCTP_FORWARD_SLOTS;
		link->ForwardCount--;

		source = MCTP_FindRoute( owner, packet[6] );

		if ( ( now - link->ForwardAt[slot] <= MCTP_MT4 ) && ( source ) &&
			( source->Interface == link->ForwardFrom[slot] ) && ( MCTP_FindRoute( owner, packet[5] ) == link ) )
		{
			memcpy( link->Tx + size, packet, frame );

			size += frame;
			destination = packet[5];
		}
	}

	if ( size )
	{
		link->PreferClient = TRUE;

		SendPacket( link, link->Tx, size, MCTP_TX_FORWARD );
	}
}

// --

S32
MCTP_PumpLink( struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
{
	U8 tries;

	if ( ( ! FinishSend( owner, link, now ) ) || ( ! Receive( owner, link, now ) ) )
	{
		return ( FALSE );
	}

	if ( link->TxKind )
	{
		return ( TRUE );
	}

	if ( link->ResponseLength )
	{
		SendPacket( link, link->Response, link->ResponseLength, MCTP_TX_RESPONSE );

		link->ResponseLength = 0;

		return ( TRUE );
	}

	if ( owner->Passive )
	{
		if ( ( ! owner->EID ) && ( now >= link->Ready ) )
		{
			if ( ( link->ReplyLength ) || ( link->Attempt == MCTP_RETRIES + 1 ) )
			{
				link->Attempt = 0;
				link->ReplyLength = 0;
				link->Ready = now + MCTP_MT4;
			}
			else
			{
				if ( ! link->Attempt )
				{
					link->Instance = ( link->Instance + 1 ) & MCTP_INSTANCE_MASK;
					link->Tag = ( link->Tag + 1 ) & MCTP_TAG_MASK;

					Legacy_MCTPRequest( link->Request, 0, MCTP_NOTIFY, 0, 0, link->Instance, link->Tag );
				}

				link->Attempt++;
				link->Ready = now + MCTP_MT2 + MCTP_MT3;

				SendPacket( link, link->Request, MCTP_CONTROL_HEADER, MCTP_TX_REQUEST );
			}
		}
		else
		{
			SendData( owner, link, now );
		}

		return ( TRUE );
	}

	if ( ( link->Notified ) && ( ! link->Attempt ) )
	{
		link->Notified = FALSE;

		if ( ( link->Stage != MCTP_STAGE_PREPARE ) && ( link->Stage != MCTP_STAGE_DISCOVER ) )
		{
			link->Known = FALSE;
			link->PoolActive = FALSE;
			link->ForwardCount = 0;

			Stage( link, link->Full ? MCTP_STAGE_PREPARE : MCTP_STAGE_DISCOVER, link->Ready );
		}
	}

	if ( now < link->Ready )
	{
		return ( TRUE );
	}

	if ( link->Stage == MCTP_STAGE_ONLINE )
	{
		if ( MCTP_Conflict( owner, link ) )
		{
			Stage( link, MCTP_STAGE_SELECT, now );
		}
		else if ( now >= link->ProbeAt )
		{
			Stage( link, MCTP_STAGE_PROBE, now );
		}
		else if ( ( owner->Bridge ) && ( link->PoolActive ) && ( now >= link->RouteAt ) )
		{
			Stage( link, MCTP_STAGE_UPDATE, now );
		}
		else
		{
			SendData( owner, link, now );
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
		if ( ( link->Known ) && ( ( link->Stage == MCTP_STAGE_PROBE ) || ( link->Stage == MCTP_STAGE_UPDATE ) ) )
		{
			SendData( owner, link, now );
		}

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

	if ( ( ! link->RequestLength ) && ( ! StartRequest( owner, link, now ) ) )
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
