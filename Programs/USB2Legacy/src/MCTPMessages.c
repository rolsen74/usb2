
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MCTPOwner.h"

// --

#define MCTP_MESSAGE_UNIT 64U
#define MCTP_MESSAGE_EXPIRY MCTP_MT4
#define MCTP_CLIENT_LEASE 30000000U

// --

S32
MCTP_OpenClients( struct MCTPOwner *owner )
{
	struct MsgPort *port;

	S32 added;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( FALSE );
	}

	port->mp_Node.ln_Name = USB2_MCTP_PORT;

	Forbid();

	added = ! FindPort( USB2_MCTP_PORT );

	if ( added )
	{
		AddPort( port );
	}

	Permit();

	if ( ! added )
	{
		FreeSysObject( ASOT_PORT, port );

		return ( FALSE );
	}

	owner->ClientPort = port;

	return ( TRUE );
}

// --

void
MCTP_ClientDone( struct MCTPOwner *owner, S32 result, U64 now )
{
	struct USB2_MCTP_Message *message;
	struct MCTPLink *link;

	U8 tag;

	message = owner->ClientSend;
	link = owner->ClientLink;

	if ( message )
	{
		tag = message->Tag & MCTP_TAG_MASK;

		if ( message->Tag & MCTP_TAG_OWNER )
		{
			if ( link->TagUntil[tag] == ~(U64) 0 )
			{
				link->TagUntil[tag] = owner->ClientOffset ? now + MCTP_MESSAGE_EXPIRY : 0;
			}
		}
		else if ( result == USB2MCTP_Okay )
		{
			link->ClientReplyUntil = 0;
		}

		owner->ClientSend = NULL;
		owner->ClientLink = NULL;
		message->Result = result;

		ReplyMsg( &message->Msg );
	}
}

// --

void
MCTP_CloseClients( struct MCTPOwner *owner )
{
	struct USB2_MCTP_Message *message;

	if ( ! owner->ClientPort )
	{
		return;
	}

	RemPort( owner->ClientPort );

	MCTP_ClientDone( owner, USB2MCTP_TransferFailed, 0 );

	while ( ( message = (PTR) GetMsg( owner->ClientPort ) ) )
	{
		if ( message->Msg.mn_Length >= sizeof( *message ) )
		{
			message->Result = USB2MCTP_TransferFailed;
		}

		ReplyMsg( &message->Msg );
	}

	FreeSysObject( ASOT_PORT, owner->ClientPort );
}

// --

static S32
ReceiveMessage( struct MCTPOwner *owner, struct USB2_MCTP_Message *message, U64 now )
{
	struct MCTPLink *link;

	for ( link = owner->Links; link; link = link->Next )
	{
		if ( ( link->MessageComplete ) && ( now < link->MessageDeadline ) )
		{
			message->EID = link->MessageSource;
			message->Tag = link->MessageTag;
			message->Length = link->MessageUsed;

			memcpy( message->Data, link->Message, link->MessageUsed );

			if ( link->MessageTag & MCTP_TAG_OWNER )
			{
				link->ClientReplyPeer = link->MessageSource;
				link->ClientReplyTag = link->MessageTag & MCTP_TAG_MASK;
				link->ClientReplyUntil = now + MCTP_MESSAGE_EXPIRY;
			}

			link->MessageUsed = 0;
			link->MessageComplete = FALSE;

			return ( USB2MCTP_Okay );
		}
	}

	return ( USB2MCTP_Empty );
}

// --

static S32
StartMessage( struct MCTPOwner *owner, struct USB2_MCTP_Message *message, U64 now )
{
	struct MCTPLink *link;

	U8 tag;
	U32 other;

	if ( ( ! message->Length ) || ( message->Length > sizeof( message->Data ) ) ||
		( ! ( message->Data[0] & 127 ) ) || ( message->Tag & ~15 ) || ( message->EID < MCTP_EID_MIN ) ||
		( message->EID == MCTP_BROADCAST ) || ( message->EID == owner->EID ) )
	{
		return ( USB2MCTP_Invalid );
	}

	if ( owner->ClientSend )
	{
		return ( USB2MCTP_Busy );
	}

	link = MCTP_FindRoute( owner, message->EID );

	if ( link )
	{
		tag = message->Tag & MCTP_TAG_MASK;

		if ( message->Tag & MCTP_TAG_OWNER )
		{
			if ( ( ( link->Attempt ) && ( link->Tag == tag ) ) || ( link->MessageComplete ) )
			{
				return ( USB2MCTP_Busy );
			}

			for ( other = 0; other <= MCTP_TAG_MASK; other++ )
			{
				if ( now < link->TagUntil[other] )
				{
					return ( USB2MCTP_Busy );
				}
			}

			link->TagUntil[tag] = ~(U64) 0;
			link->TagPeer[tag] = message->EID;
		}
		else if ( ( now >= link->ClientReplyUntil ) ||
			( link->ClientReplyTag != tag ) || ( link->ClientReplyPeer != message->EID ) )
		{
			return ( USB2MCTP_Invalid );
		}

		owner->ClientSend = message;
		owner->ClientLink = link;
		owner->ClientOffset = 0;
		owner->ClientSequence = 0;
		owner->ClientDeadline = now + MCTP_MESSAGE_EXPIRY;

		return ( USB2MCTP_Okay );
	}

	return ( USB2MCTP_NoRoute );
}

// --

static void
ReleaseClient( struct MCTPOwner *owner, U64 now )
{
	struct MCTPLink *link;

	MCTP_ClientDone( owner, USB2MCTP_TransferFailed, now );

	owner->ClientOwner = NULL;

	for ( link = owner->Links; link; link = link->Next )
	{
		link->ClientReplyUntil = 0;
		link->MessageUsed = 0;
		link->MessageComplete = FALSE;
	}
}

// --

void
MCTP_PollClients( struct MCTPOwner *owner, U64 now )
{
	struct USB2_MCTP_Message *message;

	U32 count;
	S32 result;

	if ( ! owner->ClientPort )
	{
		return;
	}

	if ( ( owner->ClientOwner ) && ( now >= owner->ClientLease ) )
	{
		ReleaseClient( owner, now );
	}
	else if ( ( owner->ClientSend ) && ( now >= owner->ClientDeadline ) )
	{
		MCTP_ClientDone( owner, USB2MCTP_TransferFailed, now );
	}

	for ( count = 0; count < 8; count++ )
	{
		message = (PTR) GetMsg( owner->ClientPort );

		if ( ! message )
		{
			break;
		}

		if ( message->Msg.mn_Length >= sizeof( *message ) )
		{
			result = USB2MCTP_Invalid;

			if ( ( message->Version == USB2_MCTP_VERSION ) && ( message->Msg.mn_ReplyPort ) )
			{
				if ( message->Command == USB2MCTP_Claim )
				{
					result = USB2MCTP_Busy;

					if ( ! owner->ClientOwner )
					{
						owner->ClientOwner = message->Msg.mn_ReplyPort;
						owner->ClientLease = now + MCTP_CLIENT_LEASE;
						owner->ClientToken++;
						message->Token = owner->ClientToken;
						result = USB2MCTP_Okay;
					}
				}
				else if ( ( owner->ClientOwner == message->Msg.mn_ReplyPort ) &&
					( owner->ClientToken == message->Token ) )
				{
					owner->ClientLease = now + MCTP_CLIENT_LEASE;

					switch ( message->Command )
					{
						case USB2MCTP_Release:
							ReleaseClient( owner, now );

							result = USB2MCTP_Okay;
							break;

						case USB2MCTP_Send:
							result = StartMessage( owner, message, now );

							if ( result == USB2MCTP_Okay )
							{
								continue;
							}
							break;

						case USB2MCTP_Receive:
							result = ReceiveMessage( owner, message, now );
							break;
					}
				}
			}

			message->Result = result;
		}

		ReplyMsg( &message->Msg );
	}
}

// --

U8
MCTP_ClientPacket( struct MCTPOwner *owner, U8 *packet )
{
	struct USB2_MCTP_Message *message;

	U32 length;
	U8 flags;

	message = owner->ClientSend;
	length = message->Length - owner->ClientOffset;
	flags = message->Tag | ( owner->ClientSequence << 4 );

	if ( ! owner->ClientOffset )
	{
		flags |= 0x80;
	}

	if ( length > MCTP_MESSAGE_UNIT )
	{
		length = MCTP_MESSAGE_UNIT;
	}
	else
	{
		flags |= 0x40;
	}

	memcpy( packet + MCTP_USB_HEADER + 4, message->Data + owner->ClientOffset, length );

	Legacy_MCTPFrameHeader( packet, MCTP_USB_HEADER + 4 + length );

	packet[4] = 1;
	packet[5] = message->EID;
	packet[6] = owner->EID;
	packet[7] = flags;
	owner->ClientSequence = ( owner->ClientSequence + 1 ) & 3;
	owner->ClientOffset += length;

	return ( MCTP_USB_HEADER + 4 + length );
}

// --

void
MCTP_ReceiveMessage( struct MCTPLink *link, const U8 *packet, U32 size, U64 now )
{
	U32 length;
	U8 sequence;
	U8 tag;

	length = size - MCTP_USB_HEADER - 4;
	tag = packet[7] & 15;
	sequence = ( packet[7] >> 4 ) & 3;

	if ( now >= link->MessageDeadline )
	{
		link->MessageUsed = 0;
		link->MessageComplete = FALSE;
	}

	if ( ( link->MessageComplete ) || ( length > MCTP_MESSAGE_UNIT ) ||
		( ( ! ( packet[7] & 0x40 ) ) && ( length != MCTP_MESSAGE_UNIT ) ) )
	{
		return;
	}

	if ( packet[7] & 0x80 )
	{
		if ( ( ! ( packet[8] & 127 ) ) || ( ( link->MessageUsed ) &&
			( ( packet[6] != link->MessageSource ) || ( tag != link->MessageTag ) ) ) )
		{
			return;
		}

		if ( ( ! ( tag & MCTP_TAG_OWNER ) ) && ( ( now >= link->TagUntil[tag] ) || ( link->TagPeer[tag] != packet[6] ) ) )
		{
			return;
		}

		link->MessageUsed = 0;
		link->MessageSource = packet[6];
		link->MessageTag = tag;
		link->MessageSequence = sequence;
		link->MessageDeadline = now + MCTP_MESSAGE_EXPIRY;
	}
	else if ( ( ! link->MessageUsed ) || ( packet[6] != link->MessageSource ) || ( tag != link->MessageTag ) )
	{
		return;
	}

	if ( sequence != link->MessageSequence )
	{
		link->MessageUsed = 0;

		return;
	}

	if ( length > sizeof( link->Message ) - link->MessageUsed )
	{
		link->MessageUsed = 0;

		return;
	}

	memcpy( link->Message + link->MessageUsed, packet + MCTP_USB_HEADER + 4, length );

	link->MessageUsed += length;
	link->MessageSequence = ( sequence + 1 ) & 3;

	if ( packet[7] & 0x40 )
	{
		link->MessageComplete = TRUE;

		if ( ! ( tag & MCTP_TAG_OWNER ) )
		{
			link->TagUntil[tag] = 0;
		}
	}
}

// --
