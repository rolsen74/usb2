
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
#define MCTP_USB_BINDING 3
#define MCTP_ROUTES_PER_PAGE 7

// --

struct MCTPLink *
MCTP_FindRoute( const struct MCTPOwner *owner, U8 eid )
{
	struct MCTPLink *link;

	if ( ( eid < MCTP_EID_MIN ) || ( eid == MCTP_BROADCAST ) || ( eid == owner->EID ) )
	{
		return ( NULL );
	}

	for ( link = owner->Links; link; link = link->Next )
	{
		if ( ( link->Faulted ) || ( link->Detached ) )
		{
			continue;
		}

		if ( owner->Passive )
		{
			return ( owner->EID ? link : NULL );
		}

		if ( ( link->Known ) && ( ( link->Stage == MCTP_STAGE_ONLINE ) || ( link->Stage == MCTP_STAGE_PROBE ) ||
			( link->Stage == MCTP_STAGE_UPDATE ) ) && ( ! MCTP_Conflict( owner, link ) ) &&
			( ( eid == link->Current ) || ( ( link->PoolActive ) && ( eid >= link->PoolFirst ) &&
				( eid < (U32) link->PoolFirst + link->PoolCount ) ) ) )
		{
			return ( link );
		}
	}

	return ( NULL );
}

// --

void
MCTP_Forward( struct MCTPOwner *owner, const struct MCTPLink *from, const U8 *packet, U32 size, U64 now )
{
	struct MCTPLink *next;

	U32 slot;

	if ( ( ! owner->Bridge ) || ( size > MCTP_BASE_FRAME ) )
	{
		return;
	}

	if ( MCTP_FindRoute( owner, packet[6] ) != from )
	{
		return;
	}

	next = MCTP_FindRoute( owner, packet[5] );

	if ( ( ! next ) || ( next == from ) || ( next->ForwardCount == MCTP_FORWARD_SLOTS ) )
	{
		return;
	}

	slot = ( next->ForwardRead + next->ForwardCount ) % MCTP_FORWARD_SLOTS;

	memcpy( next->Forward[slot], packet, size );

	Legacy_MCTPFrameHeader( next->Forward[slot], size );

	next->Forward[slot][4] &= 15;
	next->ForwardAt[slot] = now;
	next->ForwardFrom[slot] = from->Interface;
	next->ForwardCount++;
}

// --

static U8
GetRoutes( const struct MCTPOwner *owner, U8 handle, U8 *reply )
{
	struct MCTPLink *route;

	U8 *entry;
	U32 eid;
	U32 count;
	U32 start;
	U8 type;
	U8 range;

	count = 0;
	start = handle ? handle : MCTP_EID_MIN;
	reply[12] = MCTP_BROADCAST;

	for ( eid = start; eid <= MCTP_EID_MAX; eid++ )
	{
		route = MCTP_FindRoute( owner, eid );

		if ( ( ! route ) || ( ! route->PortValid ) || ( ! route->Address ) || ( route->Identity.Number > 15 ) )
		{
			continue;
		}

		if ( eid == route->Current )
		{
			type = route->PeerBridge ? 0x80 : 0;
			range = 1;
		}
		else if ( eid == route->PoolFirst )
		{
			type = 0xc0;
			range = route->PoolCount;
		}
		else
		{
			continue;
		}

		if ( count == MCTP_ROUTES_PER_PAGE )
		{
			reply[12] = eid;
			break;
		}

		entry = reply + 14 + count * 8;
		entry[0] = range;
		entry[1] = eid;
		entry[2] = type | route->PortNumber;
		entry[3] = MCTP_USB_BINDING;
		entry[4] = route->Medium;
		entry[5] = 2;
		entry[6] = route->Address;
		entry[7] = route->Identity.Number;
		count++;
	}

	reply[11] = 0;
	reply[13] = count;

	return ( 14 + count * 8 );
}

// --

U8
MCTP_BuildRouteUpdate( const struct MCTPOwner *owner, struct MCTPLink *link, U8 *request )
{
	struct MCTPLink *route;

	U8 *entry;
	U32 eid;
	U32 count;
	U32 size;
	U8 type;
	U8 range;

	link->RouteNext = 0;
	count = 0;
	eid = link->RouteCursor ? link->RouteCursor : MCTP_EID_MIN;

	for ( ; eid <= MCTP_EID_MAX; eid++ )
	{
		route = MCTP_FindRoute( owner, eid );

		if ( ( ! route ) || ( route == link ) || ( ! route->Address ) || ( route->Identity.Number > 15 ) ||
			( ! link->PortValid ) || ( ! route->PortValid ) || ( link->PortNumber != route->PortNumber ) )
		{
			continue;
		}

		if ( eid == route->Current )
		{
			type = route->PeerBridge ? 2 : 0;
			range = 1;
		}
		else if ( eid == route->PoolFirst )
		{
			type = 3;
			range = route->PoolCount;
		}
		else
		{
			continue;
		}

		// 3 control bytes, one count byte, and five bytes per entry.
		if ( count == 12 )
		{
			link->RouteNext = eid;
			break;
		}

		entry = request + 12 + count * 5;
		entry[0] = type;
		entry[1] = range;
		entry[2] = eid;
		entry[3] = route->Address;
		entry[4] = route->Identity.Number;
		count++;
	}

	if ( ! count )
	{
		return ( 0 );
	}

	request[11] = count;
	size = 12 + count * 5;

	Legacy_MCTPFrameHeader( request, size );

	return ( size );
}

// --

U8
MCTP_RouteReply( const struct MCTPOwner *owner, const struct MCTPLink *link, const U8 *packet, U32 size, U8 *reply )
{
	struct MCTPLink *route;

	U8 length;
	U8 target;

	length = MCTP_CONTROL_HEADER + 1;
	reply[11] = MCTP_CC_INVALID_LENGTH;

	if ( size != MCTP_CONTROL_HEADER + ( packet[10] == MCTP_QUERY_HOP ? 2 : 1 ) )
	{
		return ( length );
	}

	target = packet[11];
	reply[11] = MCTP_CC_INVALID_DATA;

	if ( target == MCTP_BROADCAST )
	{
		return ( length );
	}

	if ( packet[10] == MCTP_GET_ROUTING_TABLE )
	{
		return ( GetRoutes( owner, target, reply ) );
	}

	route = MCTP_FindRoute( owner, target );

	if ( packet[10] == MCTP_QUERY_HOP )
	{
		if ( ( route ) || ( target == owner->EID ) )
		{
			reply[11] = 0;
			reply[12] = ( ( route ) && ( route != link ) ) ? route->Current : 0;
			reply[13] = 0xff;

			memset( reply + 14, 0, 4 );

			length += 6;
		}
	}
	else if ( ( route ) && ( route->Address ) && ( route->Identity.Number <= 15 ) &&
		( link->PortValid ) && ( route->PortValid ) && ( link->PortNumber == route->PortNumber ) )
	{
		reply[11] = 0;
		reply[12] = route->Current;
		reply[13] = route->Address;
		reply[14] = route->Identity.Number;
		length += 3;
	}

	return ( length );
}

// --
