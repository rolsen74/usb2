
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MCTPOwner.h"

#include <proto/dos.h>

// --

#define MCTP_SCAN_INTERVAL 1000000U

// --

static void
CloseLink( struct MCTPLink *link )
{
	MCTP_StopLink( link );

	if ( link->Out )
	{
		USB2_EPRes_Release( link->Out );
	}

	if ( link->In )
	{
		USB2_EPRes_Release( link->In );
	}

	if ( link->Reg )
	{
		Legacy_Unregister( link->Reg );
	}

	free( link );
}

// --

static struct MCTPLink *
FindLink( const struct MCTPOwner *owner, USB2_ID id )
{
	struct MCTPLink *link;

	for ( link = owner->Links; link; link = link->Next )
	{
		if ( link->Interface == id )
		{
			return ( link );
		}
	}

	return ( NULL );
}

// --

static S32
OpenLink( struct MCTPOwner *owner, const struct LegacyTarget *target, U64 now, S32 initial )
{
	struct MCTPLink *link;

	link = calloc( 1, sizeof( *link ) );

	if ( ! link )
	{
		return ( FALSE );
	}

	link->Interface = target->Interface.IFC_ID;
	link->Function = target->Interface.FKT_ID;
	link->Identity.Number = target->Interface.IFC_Num;
	link->Identity.Vendor = LE_SWAP16( target->Device.VendorID );
	link->Identity.Product = LE_SWAP16( target->Device.DeviceID );

	if ( ( USB2_Attr_Get( link->Function, USB2Tag_Attr_PortPath, &link->Identity.Path,
		sizeof( link->Identity.Path ) ) != sizeof( link->Identity.Path ) ) ||
		( link->Identity.Path.Depth > sizeof( link->Identity.Path.Ports ) ) )
	{
		link->Identity.Path.Depth = 0;
	}

	link->Reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &link->Interface,
		USB2Tag_Reg_Title, "MCTP USB bus owner", TAG_END );

	if ( ! link->Reg )
	{
		goto bailout;
	}

	link->In = USB2_EPRes_ObtainTags( link->Reg, USB2Tag_EPRes_InterfaceNr, link->Identity.Number,
		USB2Tag_EPRes_EndPointNr, target->Inputs[0], USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
		USB2Tag_EPRes_MsgPort, owner->Port, TAG_END );

	if ( ! link->In )
	{
		goto bailout;
	}

	link->Out = USB2_EPRes_ObtainTags( link->Reg, USB2Tag_EPRes_InterfaceNr, link->Identity.Number,
		USB2Tag_EPRes_EndPointNr, target->Outputs[0], USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
		USB2Tag_EPRes_MsgPort, owner->Port, TAG_END );

	if ( ( ! link->Out ) || ( link->In->EndPointMax != MCTP_USB_PACKET ) ||
		( link->Out->EndPointMax != MCTP_USB_PACKET ) )
	{
		goto bailout;
	}

	link->Stage = initial ? MCTP_STAGE_PREPARE : MCTP_STAGE_DISCOVER;
	link->Full = initial;
	link->Ready = now < owner->Startup ? owner->Startup : now;
	link->Instance = ( now ^ ( now >> 10 ) ) & MCTP_INSTANCE_MASK;
	link->Tag = ( now >> 7 ) & MCTP_TAG_MASK;
	link->Next = owner->Links;
	owner->Links = link;

	return ( TRUE );

bailout:

	CloseLink( link );

	return ( FALSE );
}

// --

static S32
Scan( struct MCTPOwner *owner, U64 now, S32 initial )
{
	struct LegacyTarget target;

	U32 index;
	S32 complete;
	S32 matched;

	complete = TRUE;

	for ( index = 0; ; index++ )
	{
		memset( &target, 0, sizeof( target ) );

		if ( ! USB2_Ifc_FindTags( USB2Tag_Find_Class, 0x14, USB2Tag_Find_SeeClaimed, TRUE,
			USB2Tag_Find_Index, index, USB2Tag_Find_Copy, &target.Interface, TAG_END ) )
		{
			break;
		}

		if ( FindLink( owner, target.Interface.IFC_ID ) )
		{
			continue;
		}

		matched = Legacy_MCTPMatch( &target );

		if ( ( matched < 0 ) || ( ( matched > 0 ) && ( ! OpenLink( owner, &target, now, initial ) ) ) )
		{
			complete = FALSE;
		}
	}

	return ( complete );
}

// --

static S32
Detached( struct MCTPLink *link )
{
	struct USB2_NotifyMessage *message;

	S32 detached;

	detached = FALSE;

	while ( ( message = (PTR) GetMsg( link->Reg->Stack_MsgPort ) ) )
	{
		detached |= message->nm_Command == USBNC_Detached;

		ReplyMsg( (PTR) message );
	}

	return ( detached );
}

// --

static S32
InterfaceChanged( struct MsgPort *events )
{
	struct USB2_NotifyMessage *message;

	S32 changed;

	changed = FALSE;

	while ( ( message = (PTR) GetMsg( events ) ) )
	{
		changed |= ( message->nm_Command == USBNC_Adding ) || ( message->nm_Command == USBNC_Removing );

		ReplyMsg( (PTR) message );
	}

	return ( changed );
}

// --

static S32
RunOwner( struct MCTPOwner *owner, struct MsgPort *events )
{
	struct MCTPLink **entry;
	struct MCTPLink *link;

	U64 now;
	U64 next_scan;
	S32 scan;
	S32 complete;
	S32 initial;
	S32 reported;

	now = Legacy_MCTPNow();

	if ( ! now )
	{
		return ( FALSE );
	}

	owner->Startup = now + MCTP_MT4;
	next_scan = 0;
	initial = TRUE;
	complete = FALSE;
	reported = FALSE;

	printf( "MCTP USB bus owner EID %u, pool %u-%u. Press Ctrl-C to stop.\n",
		(unsigned) owner->EID, (unsigned) owner->First, (unsigned) owner->Last );

	while ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		now = Legacy_MCTPNow();

		if ( ! now )
		{
			return ( FALSE );
		}

		scan = InterfaceChanged( events ) || ( now >= next_scan );

		entry = &owner->Links;

		while ( ( link = *entry ) )
		{
			if ( Detached( link ) )
			{
				*entry = link->Next;

				MCTP_ReleaseLink( owner, link, now );

				CloseLink( link );

				scan = TRUE;
			}
			else
			{
				entry = &link->Next;
			}
		}

		if ( scan )
		{
			complete = Scan( owner, now, initial );

			next_scan = now + MCTP_SCAN_INTERVAL;

			if ( InterfaceChanged( events ) )
			{
				next_scan = 0;
				complete = FALSE;
			}
			else if ( complete )
			{
				initial = FALSE;
				reported = FALSE;
			}
			else if ( ! reported )
			{
				fputs( "MCTP allocation paused because an interface could not be read or claimed.\n", stderr );

				reported = TRUE;
			}

			MCTP_CheckLeases( owner, now );
		}

		owner->CanAssign = complete && ( now >= owner->Startup );

		for ( link = owner->Links; link; link = link->Next )
		{
			owner->CanAssign &= link->Known;
		}

		for ( link = owner->Links; link; link = link->Next )
		{
			if ( InterfaceChanged( events ) )
			{
				owner->CanAssign = FALSE;
				next_scan = 0;
			}

			if ( ( ! link->Faulted ) && ( ! MCTP_PumpLink( owner, link, now ) ) )
			{
				// Leave a failed interface reserved until USB reports detach.
				link->Faulted = TRUE;

				MCTP_StopLink( link );

				fprintf( stderr, "MCTP %04X:%04X interface %lu stopped after a USB transfer error.\n",
					(unsigned) link->Identity.Vendor, (unsigned) link->Identity.Product,
					(unsigned long) link->Identity.Number );
			}

			owner->CanAssign &= link->Known;
		}

		Delay( 1 );
	}

	return ( TRUE );
}

// --

S32
Legacy_MCTPOwner( const char *owner_text, const char *first_text, const char *last_text )
{
	struct SignalSemaphore singleton;
	struct MCTPOwner *owner;
	struct MsgPort *events;
	struct Message *message;
	struct MCTPLink *link;

	PTR subscription;
	U32 eid;
	U32 first;
	U32 last;
	S32 result;
	S32 locked;

	if ( ( ! Legacy_Number( owner_text, MCTP_EID_MAX, &eid ) ) || ( eid < MCTP_EID_MIN ) ||
		( ! Legacy_Number( first_text, MCTP_EID_MAX, &first ) ) || ( first < MCTP_EID_MIN ) ||
		( ! Legacy_Number( last_text, MCTP_EID_MAX, &last ) ) || ( last < first ) ||
		( ( first == last ) && ( first == eid ) ) )
	{
		return ( FALSE );
	}

	InitSemaphore( &singleton );

	singleton.ss_Link.ln_Name = "USB2Legacy MCTP bus owner";

	Forbid();

	locked = ! FindSemaphore( singleton.ss_Link.ln_Name );

	if ( locked )
	{
		AddSemaphore( &singleton );
	}

	Permit();

	if ( ! locked )
	{
		fputs( "A USB2Legacy MCTP bus owner is already running.\n", stderr );

		return ( FALSE );
	}

	owner = calloc( 1, sizeof( *owner ) );

	result = FALSE;
	events = NULL;

	if ( ! owner )
	{
		goto bailout;
	}

	owner->EID = eid;
	owner->First = first;
	owner->Last = last;

	owner->Port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	events = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ( ! owner->Port ) || ( ! events ) )
	{
		goto bailout;
	}

	subscription = USB2_Notify_Add( USBNT_Interface, events );

	if ( subscription )
	{
		result = RunOwner( owner, events );

		USB2_Notify_Remove( subscription );

		while ( ( message = GetMsg( events ) ) )
		{
			ReplyMsg( message );
		}
	}

bailout:

	if ( owner )
	{
		while ( ( link = owner->Links ) )
		{
			owner->Links = link->Next;

			CloseLink( link );
		}

		if ( owner->Port )
		{
			FreeSysObject( ASOT_PORT, owner->Port );
		}

		free( owner );
	}

	if ( events )
	{
		FreeSysObject( ASOT_PORT, events );
	}

	RemSemaphore( &singleton );

	return ( result );
}

// --
