
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MCTPOwner.h"

// --

#define MCTP_RECLAIM 5000000U
#define MCTP_RECHECK 2500000U
#define MCTP_ABSENCE_CHECKS 3

// --

static S32
SameIdentity( const struct MCTPIdentity *saved, const struct MCTPIdentity *peer )
{
	static const U8 zero[MCTP_UUID_SIZE] = { 0 };

	return ( ( peer->Path.Depth ) && ( saved->Path.Depth == peer->Path.Depth ) &&
		( saved->Path.Controller == peer->Path.Controller ) && ( saved->Path.IsPCI == peer->Path.IsPCI ) &&
		( saved->Number == peer->Number ) && ( saved->Vendor == peer->Vendor ) && ( saved->Product == peer->Product ) &&
		( ! memcmp( saved->Path.Ports, peer->Path.Ports, peer->Path.Depth ) ) &&
		( memcmp( peer->UUID, zero, sizeof( zero ) ) ) &&
		( ! memcmp( saved->UUID, peer->UUID, sizeof( zero ) ) ) );
}

// --

static S32
Observed( const struct MCTPOwner *owner, const struct MCTPLink *link, U8 eid )
{
	const struct MCTPLink *peer;

	for ( peer = owner->Links; peer; peer = peer->Next )
	{
		if ( ( peer != link ) && ( peer->Current == eid ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

S32
MCTP_Conflict( const struct MCTPOwner *owner, const struct MCTPLink *link )
{
	return ( ( link->Current ) &&
		( ( link->Current == owner->EID ) || ( Observed( owner, link, link->Current ) ) ||
		( ( owner->Leases[link->Current].Interface ) &&
		( owner->Leases[link->Current].Interface != link->Interface ) ) ) );
}

// --

S32
MCTP_CanSet( const struct MCTPOwner *owner, const struct MCTPLink *link )
{
	return ( ( owner->Leases[link->Assigned].Interface == link->Interface ) &&
		( ! owner->Leases[link->Assigned].Pooled ) &&
		( ! Observed( owner, link, link->Assigned ) ) );
}

// --

static U8
Claim( struct MCTPOwner *owner, struct MCTPLink *link, U8 eid )
{
	struct MCTPLease *lease;

	lease = &owner->Leases[eid];
	lease->Identity = link->Identity;
	lease->Interface = link->Interface;
	lease->Function = link->USBInterface.FKT_ID;
	lease->Static = link->StaticEID == eid;
	lease->Pooled = FALSE;
	lease->MissingChecks = 0;
	lease->CheckAt = 0;
	lease->Reclaimed = 0;
	link->Assigned = eid;

	return ( eid );
}

// --

U8
MCTP_Reserve( struct MCTPOwner *owner, struct MCTPLink *link )
{
	struct MCTPLease *lease;

	U32 eid;
	U32 oldest;

	if ( ( link->Assigned ) && ( ( ! link->Static ) || ( link->Assigned == link->Current ) ) &&
		( MCTP_CanSet( owner, link ) ) )
	{
		return ( Claim( owner, link, link->Assigned ) );
	}

	for ( eid = MCTP_EID_MIN; eid <= MCTP_EID_MAX; eid++ )
	{
		lease = &owner->Leases[eid];

		if ( ( eid != owner->EID ) && ( ! lease->Pooled ) && ( ( ! link->Static ) || ( eid == link->Current ) ) &&
			( ( eid < link->PoolFirst ) || ( eid >= (U32) link->PoolFirst + link->PoolCount ) ) &&
			( ( lease->Interface == link->Interface ) ||
				( ( lease->CheckAt ) && ( SameIdentity( &lease->Identity, &link->Identity ) ) ) ) &&
			( ! Observed( owner, link, eid ) ) )
		{
			return ( Claim( owner, link, eid ) );
		}
	}

	eid = link->Current;

	if ( ( eid >= MCTP_EID_MIN ) && ( eid <= MCTP_EID_MAX ) && ( eid != owner->EID ) &&
		( ! owner->Leases[eid].Interface ) && ( ! Observed( owner, link, eid ) ) &&
		( ( link->Static ) || ( ! owner->Leases[eid].Reclaimed ) ) )
	{
		return ( Claim( owner, link, eid ) );
	}

	if ( link->Static )
	{
		return ( 0 );
	}

	oldest = 0;

	for ( eid = owner->First; eid <= owner->Last; eid++ )
	{
		lease = &owner->Leases[eid];

		if ( ( eid == owner->EID ) || ( lease->Interface ) || ( Observed( owner, link, eid ) ) )
		{
			continue;
		}

		if ( ! lease->Reclaimed )
		{
			return ( Claim( owner, link, eid ) );
		}

		if ( ( ! oldest ) || ( lease->Reclaimed < owner->Leases[oldest].Reclaimed ) )
		{
			oldest = eid;
		}
	}

	return ( oldest ? Claim( owner, link, oldest ) : 0 );
}

// --

S32
MCTP_ReservePool( struct MCTPOwner *owner, struct MCTPLink *link, U8 count )
{
	struct MCTPLease *lease;

	U32 eid;
	U32 first;
	U32 run;
	U32 pass;
	S32 available;

	if ( link->PoolCount )
	{
		return ( link->PoolCount == count );
	}

	for ( pass = 0; pass < 3; pass++ )
	{
		run = 0;

		for ( eid = owner->First; eid <= owner->Last; eid++ )
		{
			lease = &owner->Leases[eid];

			if ( ! pass )
			{
				available = ( lease->Pooled ) && ( lease->CheckAt ) && ( SameIdentity( &lease->Identity, &link->Identity ) );
			}
			else
			{
				available = ( ! lease->Interface ) && ( ( pass == 2 ) || ( ! lease->Reclaimed ) );
			}

			if ( ( ! available ) || ( eid == owner->EID ) || ( eid == link->Current ) || ( Observed( owner, link, eid ) ) )
			{
				run = 0;
				continue;
			}

			run++;

			if ( run == count )
			{
				first = eid + 1 - count;
				link->PoolFirst = first;
				link->PoolCount = count;

				for ( eid = first; eid < first + count; eid++ )
				{
					lease = &owner->Leases[eid];
					lease->Identity = link->Identity;
					lease->Interface = link->Interface;
					lease->Function = link->USBInterface.FKT_ID;
					lease->Reclaimed = 0;
					lease->CheckAt = 0;
					lease->MissingChecks = 0;
					lease->Pooled = TRUE;
				}

				return ( TRUE );
			}
		}
	}

	return ( FALSE );
}

// --

void
MCTP_ConfirmLease( struct MCTPOwner *owner, const struct MCTPLink *link, U64 now )
{
	struct MCTPLease *lease;

	U32 eid;

	for ( eid = MCTP_EID_MIN; eid <= MCTP_EID_MAX; eid++ )
	{
		lease = &owner->Leases[eid];

		if ( ( lease->Interface == link->Interface ) && ( eid != link->Assigned ) && ( ! lease->Static ) && ( ! lease->Pooled ) &&
			( ( eid < link->PoolFirst ) || ( eid >= (U32) link->PoolFirst + link->PoolCount ) ) )
		{
			// A fresh readback confirms this interface no longer uses the old EID.
			memset( lease, 0, sizeof( *lease ) );

			lease->Reclaimed = now;
		}
	}
}

// --

void
MCTP_ReleaseLink( struct MCTPOwner *owner, const struct MCTPLink *link, U64 now )
{
	struct MCTPLease *lease;

	U32 eid;

	for ( eid = MCTP_EID_MIN; eid <= MCTP_EID_MAX; eid++ )
	{
		lease = &owner->Leases[eid];

		if ( lease->Interface == link->Interface )
		{
			lease->CheckAt = now + MCTP_RECLAIM;
			lease->MissingChecks = 0;
		}
	}
}

// --

void
MCTP_ReclaimLink( struct MCTPOwner *owner, struct MCTPLink *link, U64 now )
{
	struct MCTPLease *lease;

	U32 eid;

	for ( eid = MCTP_EID_MIN; eid <= MCTP_EID_MAX; eid++ )
	{
		lease = &owner->Leases[eid];

		if ( ( lease->Interface == link->Interface ) && ( ! lease->Static ) )
		{
			memset( lease, 0, sizeof( *lease ) );

			lease->Reclaimed = now;
		}
	}

	link->Assigned = 0;
	link->Current = 0;
	link->PoolFirst = 0;
	link->PoolCount = 0;
	link->PoolActive = FALSE;
}

// --

void
MCTP_CheckLeases( struct MCTPOwner *owner, U64 now )
{
	struct MCTPLease *lease;
	struct USB2_Interface info;

	U32 eid;

	for ( eid = MCTP_EID_MIN; eid <= MCTP_EID_MAX; eid++ )
	{
		lease = &owner->Leases[eid];

		if ( ( ! lease->CheckAt ) || ( lease->Static ) || ( now < lease->CheckAt ) )
		{
			continue;
		}

		// Another interface on the same USB device can still be present.
		if ( ( USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &lease->Function,
			USB2Tag_Find_InterfaceNumber, lease->Identity.Number, USB2Tag_Find_SeeClaimed, TRUE,
			USB2Tag_Find_Copy, &info, TAG_END ) ) && ( info.IFC_ID == lease->Interface ) )
		{
			lease->MissingChecks = 0;
		}
		else
		{
			lease->MissingChecks++;

			if ( lease->MissingChecks == MCTP_ABSENCE_CHECKS )
			{
				memset( lease, 0, sizeof( *lease ) );

				lease->Reclaimed = now;

				printf( "MCTP EID %u reclaimed.\n", (unsigned) eid );

				continue;
			}
		}

		lease->CheckAt = now + MCTP_RECHECK;
	}
}

// --
