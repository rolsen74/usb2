
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MCTPOwner.h"

// --

#define MCTP_CC_INVALID_DATA 2
#define MCTP_CC_INVALID_LENGTH 3
#define MCTP_CC_UNSUPPORTED 5
#define MCTP_CC_TYPE_UNSUPPORTED 0x80

// --

U8
MCTP_Respond( struct MCTPOwner *owner, const struct MCTPLink *link, const U8 *packet, U32 size, U8 *reply )
{
	U8 length;
	U8 command;

	if ( ( size < MCTP_CONTROL_HEADER ) || ( size > MCTP_USB_HEADER + 4 + 64 ) ||
		( packet[8] ) || ( ( packet[7] & ( MCTP_SINGLE | MCTP_TAG_OWNER ) ) !=
			( MCTP_SINGLE | MCTP_TAG_OWNER ) ) ||
		( ( packet[9] & ( MCTP_REQUEST | MCTP_DATAGRAM ) ) != MCTP_REQUEST ) ||
		( packet[6] == MCTP_BROADCAST ) || ( ( packet[6] ) && ( packet[6] < MCTP_EID_MIN ) ) )
	{
		return ( 0 );
	}

	if ( ( ! owner->Passive ) && ( Legacy_MCTPIsNotify( packet, owner->EID ) ) )
	{
		Legacy_MCTPNotifyReply( reply, packet, owner->EID );

		return ( MCTP_CONTROL_HEADER + 1 );
	}

	command = packet[10];

	if ( ( packet[5] != owner->EID ) && ( packet[5] ) &&
		( ( ! owner->Passive ) || ( packet[5] != MCTP_BROADCAST ) ||
			( ( command != MCTP_PREPARE ) && ( command != MCTP_DISCOVER ) ) ) )
	{
		return ( 0 );
	}

	length = MCTP_CONTROL_HEADER + 1;
	reply[4] = 1;
	reply[5] = packet[6];
	reply[6] = owner->EID;
	reply[7] = MCTP_SINGLE | ( packet[7] & MCTP_TAG_MASK );
	reply[8] = 0;
	reply[9] = packet[9] & MCTP_INSTANCE_MASK;
	reply[10] = command;
	reply[11] = MCTP_CC_UNSUPPORTED;

	switch ( command )
	{
		case MCTP_PREPARE:
		case MCTP_DISCOVER:
			if ( owner->Passive )
			{
				if ( ( ! packet[6] ) ||
					( ( command == MCTP_DISCOVER ) && ( owner->Discovered ) ) )
				{
					return ( 0 );
				}

				reply[11] = MCTP_CC_INVALID_LENGTH;

				if ( size == MCTP_CONTROL_HEADER )
				{
					reply[11] = 0;
					reply[6] = 0;

					if ( command == MCTP_PREPARE )
					{
						owner->Discovered = FALSE;
					}
				}
			}
			break;

		case MCTP_SET_EID:
			if ( owner->Passive )
			{
				reply[11] = MCTP_CC_INVALID_LENGTH;

				if ( size != MCTP_CONTROL_HEADER + 2 )
				{
					break;
				}

				reply[11] = MCTP_CC_INVALID_DATA;

				if ( ( ! packet[6] ) || ( ( packet[11] & 3 ) == 2 ) )
				{
					break;
				}

				if ( ( packet[11] & 3 ) != 3 )
				{
					if ( ( packet[12] < MCTP_EID_MIN ) || ( packet[12] == MCTP_BROADCAST ) ||
						( packet[12] == packet[6] ) )
					{
						break;
					}

					reply[6] = owner->EID ? packet[5] : packet[12];
					owner->EID = packet[12];
					owner->Peer = packet[6];
				}

				owner->Discovered = TRUE;
				reply[11] = 0;
				reply[12] = 0;
				reply[13] = owner->EID;
				reply[14] = 0;
				length += 3;
			}
			break;

		case 0x15: // Query Endpoint Advanced Capabilities
			reply[11] = MCTP_CC_INVALID_LENGTH;

			if ( size == MCTP_CONTROL_HEADER )
			{
				reply[11] = 0;
				reply[12] = 1;
				reply[13] = 0;
				reply[14] = 64;
				length += 3;
			}
			break;

		case MCTP_QUERY_RECOVERY:
		case MCTP_RECOVER:
			reply[11] = MCTP_CC_INVALID_LENGTH;

			if ( size < MCTP_CONTROL_HEADER + 6 )
			{
				break;
			}

			reply[11] = MCTP_CC_INVALID_DATA;

			if ( ( packet[11] > 3 ) || ( packet[12] > 2 ) )
			{
				break;
			}

			if ( command == MCTP_QUERY_RECOVERY )
			{
				reply[11] = 0;
				reply[12] = ( size == MCTP_CONTROL_HEADER + 6 ) && ( owner->Passive ) && ( owner->EID ) &&
					( owner->Peer == packet[6] ) && ( packet[11] == 1 ) && ( packet[12] == 1 ) &&
					( packet[13] == owner->EID ) && ( ! packet[14] ) && ( ! packet[15] ) && ( ! packet[16] );
				length++;
			}
			else if ( ( size == MCTP_CONTROL_HEADER + 6 ) && ( owner->Passive ) && ( owner->EID ) &&
				( owner->Peer == packet[6] ) && ( packet[11] == 1 ) && ( packet[12] == 1 ) &&
				( packet[13] == owner->EID ) && ( ! packet[14] ) && ( ! packet[15] ) && ( ! packet[16] ) )
			{
				reply[11] = 0;
			}
			break;

		case MCTP_RESOLVE_EID:
		case MCTP_GET_ROUTING_TABLE:
		case MCTP_QUERY_HOP:
			if ( owner->Bridge )
			{
				length = MCTP_RouteReply( owner, link, packet, size, reply );
			}
			break;

		case MCTP_GET_EID:
			reply[11] = MCTP_CC_INVALID_LENGTH;

			if ( size == MCTP_CONTROL_HEADER )
			{
				reply[11] = 0;
				reply[12] = owner->EID;
				reply[13] = owner->Passive ? 0 : 0x10;
				reply[14] = 0;
				length += 3;
			}
			break;

		case MCTP_GET_VERSION:
			reply[11] = MCTP_CC_INVALID_LENGTH;

			if ( size == MCTP_CONTROL_HEADER + 1 )
			{
				reply[11] = MCTP_CC_TYPE_UNSUPPORTED;

				if ( ( packet[11] == MCTP_BASE_VERSION ) || ( ! packet[11] ) )
				{
					reply[11] = 0;
					reply[12] = 1;
					reply[13] = 0xf1;
					reply[14] = packet[11] == MCTP_BASE_VERSION ? 0xf3 : 0xf0;
					reply[15] = packet[11] == MCTP_BASE_VERSION ? 0xf0 : 0xff;
					reply[16] = 0;
					length += 5;
				}
			}
			break;

		case MCTP_GET_TYPES:
			reply[11] = MCTP_CC_INVALID_LENGTH;

			if ( size == MCTP_CONTROL_HEADER )
			{
				reply[11] = 0;
				reply[12] = 0;
				length += 1;
			}
			break;
	}

	Legacy_MCTPFrameHeader( reply, length );

	return ( length );
}

// --
