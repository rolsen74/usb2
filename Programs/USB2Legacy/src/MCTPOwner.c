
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
ClosePipes ( struct MCTPLink * link )
{
	MCTP_StopLink ( link );

	if ( link->Out )
	{
		USB2_EPRes_Release ( link->Out );

		link->Out = NULL;
	}

	if ( link->In )
	{
		USB2_EPRes_Release ( link->In );

		link->In = NULL;
	}
}

// --

static S32
OpenPipes ( struct MCTPOwner * owner, struct MCTPLink * link )
{
	link->In = USB2_EPRes_ObtainTags ( link->Reg, USB2Tag_EPRes_InterfaceNr, link->Identity.Number, USB2Tag_EPRes_EndPointNr,
									   link->Input, USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_MsgPort, owner->Port,
									   TAG_END );

	if ( ! link->In )
	{
		return ( FALSE );
	}

	link->Out = USB2_EPRes_ObtainTags ( link->Reg, USB2Tag_EPRes_InterfaceNr, link->Identity.Number, USB2Tag_EPRes_EndPointNr,
										link->Output, USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_MsgPort, owner->Port,
										TAG_END );

	if ( ( ! link->Out )
		 || ( ( ! link->Spanning )
			  && ( ( link->In->EndPointMax != MCTP_USB_PACKET ) || ( link->Out->EndPointMax != MCTP_USB_PACKET ) ) ) )
	{
		ClosePipes ( link );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static void
CloseLink ( struct MCTPLink * link )
{
	ClosePipes ( link );

	if ( link->Reg )
	{
		if ( ( link->Restore ) && ( ! link->Detached )
			 && ( ! USB2_Ifc_SetAlt ( link->Reg, &link->USBInterface, link->Previous ) ) )
		{
			fputs ( "Could not restore the previous MCTP alternate setting.\n", stderr );
		}

		Legacy_Unregister ( link->Reg );
	}

	free ( link );
}

// --

static struct MCTPLink *
FindLink ( const struct MCTPOwner * owner, USB2_ID id )
{
	struct MCTPLink * link;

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

static void
AssignPort ( struct MCTPOwner * owner, struct MCTPLink * link )
{
	U32 port;

	if ( ! link->Identity.Path.Depth )
	{
		return;
	}

	for ( port = 0; port < owner->BusCount; port++ )
	{
		if ( ( owner->BusController[port] == link->Identity.Path.Controller )
			 && ( owner->BusIsPCI[port] == link->Identity.Path.IsPCI ) )
		{
			break;
		}
	}

	if ( port < sizeof ( owner->BusIsPCI ) )
	{
		if ( port == owner->BusCount )
		{
			owner->BusController[port] = link->Identity.Path.Controller;
			owner->BusIsPCI[port]	   = link->Identity.Path.IsPCI;
			owner->BusCount++;
		}

		link->PortNumber = port;
		link->PortValid	 = TRUE;
	}
}

// --

static S32
OpenLink ( struct MCTPOwner * owner, const struct LegacyTarget * target, U64 now, S32 initial )
{
	struct MCTPLink * link;

	U32 value;

	link = calloc ( 1, sizeof ( *link ) );

	if ( ! link )
	{
		return ( FALSE );
	}

	link->Interface		   = target->Interface.IFC_ID;
	link->USBInterface	   = target->Interface;
	link->Spanning		   = target->MCTPSpanning;
	link->Input			   = target->Inputs[0];
	link->Output		   = target->Outputs[0];
	link->Alternate		   = target->Alternate;
	link->Identity.Number  = target->Interface.IFC_Num;
	link->Identity.Vendor  = LE_SWAP16 ( target->Device.VendorID );
	link->Identity.Product = LE_SWAP16 ( target->Device.DeviceID );

	if ( ( USB2_Attr_Get ( link->USBInterface.FKT_ID, USB2Tag_Attr_PortPath, &link->Identity.Path,
						   sizeof ( link->Identity.Path ) )
		   != sizeof ( link->Identity.Path ) )
		 || ( link->Identity.Path.Depth > sizeof ( link->Identity.Path.Ports ) ) )
	{
		link->Identity.Path.Depth = 0;
	}

	if ( USB2_Attr_Get ( link->USBInterface.FKT_ID, USB2Tag_Attr_USBAddress, &value, sizeof ( value ) ) == sizeof ( value ) )
	{
		link->Address = value;
	}

	if ( USB2_Attr_Get ( link->USBInterface.FKT_ID, USB2Tag_Attr_Speed, &value, sizeof ( value ) ) == sizeof ( value ) )
	{
		link->Medium = ( value >= USBSPEED_Super ) ? 0x12 : ( value == USBSPEED_High ? 0x11 : 0x10 );
	}

	AssignPort ( owner, link );

	link->Reg
		= USB2_Reg_RegisterTags ( USB2Tag_Reg_InterfaceID, &link->Interface, USB2Tag_Reg_Title, "MCTP USB bus owner", TAG_END );

	if ( ! link->Reg )
	{
		goto bailout;
	}

	if ( USB2_Attr_Get ( link->Interface, USB2Tag_Attr_ActiveAlternate, &value, sizeof ( value ) ) == sizeof ( value ) )
	{
		link->Previous = value;
	}

	link->Opening = link->Previous != link->Alternate;
	link->Faulted = link->Opening;

	if ( ( ! link->Opening ) && ( ! OpenPipes ( owner, link ) ) )
	{
		link->Faulted = TRUE;
	}

	link->Stage	   = initial ? MCTP_STAGE_PREPARE : MCTP_STAGE_DISCOVER;
	link->Full	   = initial;
	link->Ready	   = now < owner->Startup ? owner->Startup : now;
	link->Instance = ( now ^ ( now >> 10 ) ) & MCTP_INSTANCE_MASK;
	link->Tag	   = ( now >> 7 ) & MCTP_TAG_MASK;
	link->Next	   = owner->Links;
	owner->Links   = link;

	return ( TRUE );

bailout:

	CloseLink ( link );

	return ( FALSE );
}

// --

static S32
Scan ( struct MCTPOwner * owner, U64 now, S32 initial )
{
	struct LegacyTarget target;

	U32 index;
	S32 complete;
	S32 matched;

	complete = TRUE;

	for ( index = 0;; index++ )
	{
		memset ( &target, 0, sizeof ( target ) );

		if ( ! USB2_Ifc_FindTags ( USB2Tag_Find_Index, index, USB2Tag_Find_SeeClaimed, FALSE, USB2Tag_Find_Copy,
								   &target.Interface, TAG_END ) )
		{
			break;
		}

		if ( FindLink ( owner, target.Interface.IFC_ID ) )
		{
			continue;
		}

		matched = Legacy_MCTPMatch ( &target );

		if ( ( matched < 0 ) || ( ( matched > 0 ) && ( ! OpenLink ( owner, &target, now, initial ) ) ) )
		{
			complete = FALSE;
		}
	}

	return ( complete );
}

// --

static S32
Detached ( struct MCTPLink * link )
{
	struct USB2_NotifyMessage * message;

	S32 detached;

	detached = FALSE;

	while ( ( message = (PTR)GetMsg ( link->Reg->Stack_MsgPort ) ) )
	{
		detached |= message->nm_Command == USBNC_Detached;

		ReplyMsg ( (PTR)message );
	}

	return ( detached );
}

// --

static S32
InterfaceChanged ( struct MsgPort * events )
{
	struct USB2_NotifyMessage * message;

	S32 changed;

	changed = FALSE;

	while ( ( message = (PTR)GetMsg ( events ) ) )
	{
		changed |= ( message->nm_Command == USBNC_Adding ) || ( message->nm_Command == USBNC_Removing );

		ReplyMsg ( (PTR)message );
	}

	return ( changed );
}

// --

static S32
ResetInterface ( void )
{
	struct Task *			 task;
	struct MCTPLink *		 link;
	struct USB2_EPResource * resource;

	U32 direction;
	U32 cleared;
	U8	address;

	task = FindTask ( NULL );
	link = task->tc_UserData;

	if ( link->Opening )
	{
		return ( USB2_Ifc_SetAlt ( link->Reg, &link->USBInterface, link->Alternate ) );
	}

	if ( USB2_Ifc_SetAlt ( link->Reg, &link->USBInterface, link->Alternate | USB2_IFC_ALT_FORCE ) )
	{
		return ( TRUE );
	}

	// A default-only interface may reject SET_INTERFACE. Clear the bulk halts.
	for ( direction = 0; direction < 2; direction++ )
	{
		address = direction ? link->Input : link->Output;

		resource = Legacy_BulkEndpoint ( link->Reg, link->Identity.Number, address );

		if ( ! resource )
		{
			return ( FALSE );
		}

		cleared = USB2_EPRes_Destall ( resource );

		USB2_EPRes_Release ( resource );

		if ( ! cleared )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static void
CompleteRecovery ( struct MCTPOwner * owner, U64 now )
{
	struct MCTPLink *	  link;
	struct DeathMessage * death;

	if ( ! owner->Recovering )
	{
		return;
	}

	death = (PTR)GetMsg ( owner->RecoveryPort );

	if ( ! death )
	{
		return;
	}

	link			  = owner->Recovering;
	owner->Recovering = NULL;
	link->Ready		  = now + MCTP_MT4;

	if ( ( link->Opening ) && ( death->dm_ReturnCode ) )
	{
		link->Opening = FALSE;
		link->Restore = TRUE;
	}

	if ( ( link->Detached ) || ( ! death->dm_ReturnCode ) || ( ! OpenPipes ( owner, link ) ) )
	{
		return;
	}

	link->Faulted		 = FALSE;
	link->Stage			 = MCTP_STAGE_PREPARE;
	link->Full			 = TRUE;
	link->Attempt		 = 0;
	link->RequestLength	 = 0;
	link->ReplyLength	 = 0;
	link->ResponseLength = 0;
	link->Notified		 = FALSE;
	link->Drain			 = FALSE;
	link->RxOffset		 = 0;
	link->RxSize		 = 0;
	link->FrameUsed		 = 0;
	link->FrameSize		 = 0;
	link->RxMore		 = FALSE;
	link->Aggregate		 = FALSE;
	link->Deadline		 = 0;
	link->Ready			 = now;

	printf ( "MCTP %04X:%04X interface %lu reopened. Rediscovering.\n", (unsigned)link->Identity.Vendor,
			 (unsigned)link->Identity.Product, (unsigned long)link->Identity.Number );
}

// --

static void
RecoverLink ( struct MCTPOwner * owner, struct MCTPLink * link, U64 now )
{
	struct Process * process;

	if ( ( owner->Recovering ) || ( link->Detached ) || ( now < link->Ready ) )
	{
		return;
	}

	link->Ready									= now + MCTP_MT4;
	owner->RecoveryDeath.dm_Msg.mn_Node.ln_Type = NT_MESSAGE;
	owner->RecoveryDeath.dm_Msg.mn_ReplyPort	= owner->RecoveryPort;
	owner->RecoveryDeath.dm_Msg.mn_Length		= sizeof ( owner->RecoveryDeath );

	process = CreateNewProcTags (						//
		NP_Name, "USB2 MCTP recovery",					//
		NP_Entry, ResetInterface,						//
		NP_UserData, link,								//
		NP_Child, FALSE,								//
		NP_NotifyOnDeathMessage, &owner->RecoveryDeath, //
		TAG_END											//
	);

	if ( process )
	{
		owner->Recovering = link;
	}
}

// --

static S32
RunOwner ( struct MCTPOwner * owner, struct MsgPort * events )
{
	struct MCTPLink ** entry;
	struct MCTPLink *  link;

	U64 now;
	U64 next_scan;
	S32 scan;
	S32 complete;
	S32 initial;
	S32 reported;

	now = Legacy_MCTPNow ();

	if ( ! now )
	{
		return ( FALSE );
	}

	owner->Startup = now + MCTP_MT4;
	next_scan	   = 0;
	initial		   = TRUE;
	complete	   = FALSE;
	reported	   = FALSE;

	printf ( "MCTP USB %s EID %u, pool %u-%u. Press Ctrl-C to stop.\n", owner->Bridge ? "bridge" : "bus owner",
			 (unsigned)owner->EID, (unsigned)owner->First, (unsigned)owner->Last );

	while ( ! CheckSignal ( SIGBREAKF_CTRL_C ) )
	{
		now = Legacy_MCTPNow ();

		if ( ! now )
		{
			return ( FALSE );
		}

		CompleteRecovery ( owner, now );

		scan = InterfaceChanged ( events ) || ( now >= next_scan );

		entry = &owner->Links;

		while ( ( link = *entry ) )
		{
			link->Detached |= Detached ( link );

			if ( ( link->Detached ) && ( owner->Recovering != link ) )
			{
				*entry = link->Next;

				if ( owner->ClientLink == link )
				{
					MCTP_ClientDone ( owner, USB2MCTP_TransferFailed, now );
				}

				MCTP_ReleaseLink ( owner, link, now );

				CloseLink ( link );

				scan = TRUE;
			}
			else
			{
				entry = &link->Next;
			}
		}

		if ( scan )
		{
			complete = Scan ( owner, now, initial );

			next_scan = now + MCTP_SCAN_INTERVAL;

			if ( InterfaceChanged ( events ) )
			{
				next_scan = 0;
				complete  = FALSE;
			}
			else if ( complete )
			{
				initial	 = FALSE;
				reported = FALSE;
			}
			else if ( ! reported )
			{
				fputs ( "An MCTP interface could not be read or claimed. It will be retried.\n", stderr );

				reported = TRUE;
			}

			MCTP_CheckLeases ( owner, now );
		}

		MCTP_PollClients ( owner, now );

		owner->CanAssign = ( now >= owner->Startup ) && ( complete || ( now >= owner->Startup + MCTP_MT4 ) );

		for ( link = owner->Links; link; link = link->Next )
		{
			owner->CanAssign &= ( link->Known ) || ( link->Faulted ) || ( link->Quarantined );
		}

		for ( link = owner->Links; link; link = link->Next )
		{
			if ( InterfaceChanged ( events ) )
			{
				owner->CanAssign = FALSE;
				next_scan		 = 0;
			}

			if ( link->Faulted )
			{
				RecoverLink ( owner, link, now );
			}
			else if ( ! MCTP_PumpLink ( owner, link, now ) )
			{
				if ( owner->ClientLink == link )
				{
					MCTP_ClientDone ( owner, USB2MCTP_TransferFailed, now );
				}

				link->Faulted		  = TRUE;
				link->Known			  = FALSE;
				link->PoolActive	  = FALSE;
				link->PoolQuery		  = link->PoolCount != 0;
				link->ForwardCount	  = 0;
				link->MessageUsed	  = 0;
				link->MessageComplete = FALSE;
				link->Ready			  = now + MCTP_MT4;

				ClosePipes ( link );

				fprintf ( stderr, "MCTP %04X:%04X interface %lu will retry after a USB transfer error.\n",
						  (unsigned)link->Identity.Vendor, (unsigned)link->Identity.Product,
						  (unsigned long)link->Identity.Number );
			}

			owner->CanAssign &= ( link->Known ) || ( link->Faulted ) || ( link->Quarantined );
		}

		Delay ( 1 );
	}

	return ( TRUE );
}

// --

S32
Legacy_MCTPEndpoint ( struct USB2_Register * reg, const struct LegacyTarget * target )
{
	struct MCTPOwner * owner;
	struct MCTPLink *  link;

	U64 now;
	S32 result;

	owner = calloc ( 1, sizeof ( *owner ) );

	link = calloc ( 1, sizeof ( *link ) );

	result = FALSE;

	if ( ( ! owner ) || ( ! link ) )
	{
		goto bailout;
	}

	owner->Port = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ! owner->Port )
	{
		goto bailout;
	}

	owner->Passive		  = TRUE;
	owner->Links		  = link;
	link->Reg			  = reg;
	link->Spanning		  = target->MCTPSpanning;
	link->Input			  = target->Inputs[0];
	link->Output		  = target->Outputs[0];
	link->Identity.Number = target->Interface.IFC_Num;

	if ( ( ! OpenPipes ( owner, link ) ) || ( ! MCTP_OpenClients ( owner ) ) )
	{
		goto bailout;
	}

	puts ( "Waiting for the USB device to assign an MCTP endpoint ID. Press Ctrl-C to stop." );

	while ( ! CheckSignal ( SIGBREAKF_CTRL_C ) )
	{
		if ( Detached ( link ) )
		{
			break;
		}

		now = Legacy_MCTPNow ();

		if ( ( ! now ) || ( ! MCTP_PumpLink ( owner, link, now ) ) )
		{
			goto bailout;
		}

		MCTP_PollClients ( owner, now );

		Delay ( 1 );
	}

	result = TRUE;

bailout:

	if ( owner )
	{
		MCTP_CloseClients ( owner );
	}

	if ( link )
	{
		ClosePipes ( link );

		free ( link );
	}

	if ( owner )
	{
		if ( owner->Port )
		{
			FreeSysObject ( ASOT_PORT, owner->Port );
		}

		free ( owner );
	}

	return ( result );
}

// --

S32
Legacy_MCTPOwner ( const char * owner_text, const char * first_text, const char * last_text, S32 bridge )
{
	struct SignalSemaphore singleton;
	struct MCTPOwner *	   owner;
	struct MsgPort *	   events;
	struct Message *	   message;
	struct MCTPLink *	   link;

	PTR subscription;
	U32 eid;
	U32 first;
	U32 last;
	S32 result;
	S32 locked;

	if ( ( ! Legacy_Number ( owner_text, MCTP_EID_MAX, &eid ) ) || ( eid < MCTP_EID_MIN )
		 || ( ! Legacy_Number ( first_text, MCTP_EID_MAX, &first ) ) || ( first < MCTP_EID_MIN )
		 || ( ! Legacy_Number ( last_text, MCTP_EID_MAX, &last ) ) || ( last < first )
		 || ( ( first == last ) && ( first == eid ) ) )
	{
		return ( FALSE );
	}

	InitSemaphore ( &singleton );

	singleton.ss_Link.ln_Name = "USB2Legacy MCTP bus owner";

	Forbid ();

	locked = ! FindSemaphore ( singleton.ss_Link.ln_Name );

	if ( locked )
	{
		AddSemaphore ( &singleton );
	}

	Permit ();

	if ( ! locked )
	{
		fputs ( "A USB2Legacy MCTP bus owner is already running.\n", stderr );

		return ( FALSE );
	}

	owner = calloc ( 1, sizeof ( *owner ) );

	result = FALSE;
	events = NULL;

	if ( ! owner )
	{
		goto bailout;
	}

	owner->EID	  = eid;
	owner->Bridge = bridge;
	owner->First  = first;
	owner->Last	  = last;

	owner->Port = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	owner->RecoveryPort = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	events = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ( ! owner->Port ) || ( ! owner->RecoveryPort ) || ( ! events ) || ( ! MCTP_OpenClients ( owner ) ) )
	{
		goto bailout;
	}

	subscription = USB2_Notify_Add ( USBNT_Interface, events );

	if ( subscription )
	{
		result = RunOwner ( owner, events );

		USB2_Notify_Remove ( subscription );

		while ( ( message = GetMsg ( events ) ) )
		{
			ReplyMsg ( message );
		}
	}

bailout:

	if ( owner )
	{
		MCTP_CloseClients ( owner );

		if ( owner->Recovering )
		{
			WaitPort ( owner->RecoveryPort );

			GetMsg ( owner->RecoveryPort );
		}

		if ( owner->RecoveryPort )
		{
			FreeSysObject ( ASOT_PORT, owner->RecoveryPort );
		}

		while ( ( link = owner->Links ) )
		{
			owner->Links = link->Next;

			CloseLink ( link );
		}

		if ( owner->Port )
		{
			FreeSysObject ( ASOT_PORT, owner->Port );
		}

		free ( owner );
	}

	if ( events )
	{
		FreeSysObject ( ASOT_PORT, events );
	}

	RemSemaphore ( &singleton );

	return ( result );
}

// --
