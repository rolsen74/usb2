
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

#include <proto/dos.h>
#include <time.h>

// --

#define EHSET_VENDOR 0x1a0a
#define EHSET_SINGLE_STEP_DESCRIPTOR 0x0107
#define EHSET_ATTACH_TIMEOUT 60000000ULL
#define EHSET_SETUP_DELAY 15000000ULL

// --

static U64
Now( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 + 1 );
}

// --

static S32
IsFixtureDescriptor( const struct USB2_Device_Desc *desc )
{
	return ( ( desc->Length == sizeof( *desc ) ) && ( desc->DescriptorType == DSCTYPE_Device ) &&
		( LE_SWAP16( desc->VendorID ) == EHSET_VENDOR ) &&
		( LE_SWAP16( desc->DeviceID ) == EHSET_SINGLE_STEP_DESCRIPTOR ) );
}

// --

static S32
ReadPort( USB2_ID id, struct USB2_PortPath *path )
{
	U32 speed;

	return ( ( USB2_Attr_Get( id, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) == sizeof( speed ) ) &&
		( speed == USBSPEED_High ) &&
		( USB2_Attr_Get( id, USB2Tag_Attr_PortPath, path, sizeof( *path ) ) == sizeof( *path ) ) &&
		( path->Depth == 1 ) && ( path->Ports[0] ) );
}

// --

static USB2_ID
FindAttachment( struct MsgPort *events, struct USB2_PortPath *path )
{
	struct USB2_NotifyMessage *message;
	struct USB2_Device_Desc desc;

	USB2_ID id;
	S32 adding;

	while ( ( message = (PTR) GetMsg( events ) ) )
	{
		id = message->nm_ID;
		adding = ( message->nm_Type == USBNT_Function ) && ( message->nm_Command == USBNC_Adding );

		ReplyMsg( &message->nm_Message );

		if ( ( adding ) && ( USB2_Attr_Get( id, USB2Tag_Attr_DeviceDesc, &desc, sizeof( desc ) ) == sizeof( desc ) ) &&
			( IsFixtureDescriptor( &desc ) ) )
		{
			if ( ( ! path ) || ( ReadPort( id, path ) ) )
			{
				return ( id );
			}

			fputs( "EHSET requires a high-speed fixture directly on a root port. Still waiting.\n", stderr );
		}
	}

	return ( 0 );
}

// --

static USB2_ID
WaitForFixture( struct MsgPort *events, struct USB2_PortPath *path, U64 *attached )
{
	USB2_ID id;
	U64 now;
	U64 deadline;

	// Reject an existing fixture before prompting the operator to attach it.
	if ( FindAttachment( events, NULL ) )
	{
		fputs( "Disconnect the EHSET fixture before arming the test.\n", stderr );

		return ( 0 );
	}

	puts( "EHSET armed for 60 seconds. Connect fixture 1A0A:0107 to the high-speed root port under test." );

	fflush( stdout );

	now = Now();

	deadline = now + EHSET_ATTACH_TIMEOUT;

	while ( ( now ) && ( now < deadline ) && ( ! CheckSignal( SIGBREAKF_CTRL_C ) ) )
	{
		id = FindAttachment( events, path );

		if ( id )
		{
			now = Now();

			if ( ( now ) && ( now < deadline ) )
			{
				*attached = now;

				return ( id );
			}

			break;
		}

		Delay( 1 );

		now = Now();
	}

	fputs( "EHSET fixture wait ended before a new attachment was found.\n", stderr );

	return ( 0 );
}

// --

static S32
WaitForSetup( struct MsgPort *events, USB2_ID id, U64 deadline )
{
	struct USB2_NotifyMessage *message;

	U64 now;
	S32 removed;

	while ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		while ( ( message = (PTR) GetMsg( events ) ) )
		{
			removed = ( message->nm_Type == USBNT_Function ) && ( message->nm_ID == id ) &&
				( message->nm_Command == USBNC_Removing );

			ReplyMsg( &message->nm_Message );

			if ( removed )
			{
				fputs( "EHSET fixture detached during the wait.\n", stderr );

				return ( FALSE );
			}
		}

		now = Now();

		if ( ! now )
		{
			fputs( "Could not read the EHSET timer.\n", stderr );

			return ( FALSE );
		}

		if ( now >= deadline )
		{
			return ( TRUE );
		}

		Delay( 1 );
	}

	fputs( "EHSET test interrupted.\n", stderr );

	return ( FALSE );
}

// --

static S32
ReadFixtureDescriptor( USB2_ID id, const struct USB2_PortPath *original )
{
	struct USB2_Register *reg;
	struct USB2_PortPath path;
	struct USB2_Device_Desc desc;

	S32 result;

	reg = USB2_Reg_RegisterTags( USB2Tag_Reg_FunctionID, &id, USB2Tag_Reg_Title, "USB2 EHSET", TAG_END );

	if ( ! reg )
	{
		fputs( "Could not register the original EHSET fixture.\n", stderr );

		return ( FALSE );
	}

	result = FALSE;

	if ( ( reg->FKT_ID == id ) && ( ReadPort( id, &path ) ) &&
		( path.Controller == original->Controller ) && ( path.IsPCI == original->IsPCI ) &&
		( path.Ports[0] == original->Ports[0] ) &&
		( USB2_Attr_Get( id, USB2Tag_Attr_DeviceDesc, &desc, sizeof( desc ) ) == sizeof( desc ) ) &&
		( IsFixtureDescriptor( &desc ) ) && ( ! CheckSignal( SIGBREAKF_CTRL_C ) ) )
	{
		// An actual EP0 transfer is required for the setup and data packet measurement.
		result = ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Device, REQCODE_Get_Descriptor,
			DSCTYPE_Device << 8, 0, (U8 *) &desc, sizeof( desc ) ) == sizeof( desc ) ) &&
			( IsFixtureDescriptor( &desc ) );
	}

	Legacy_Unregister( reg );

	if ( result )
	{
		puts( "EHSET single-step Device Descriptor read completed." );
	}
	else
	{
		fputs( "EHSET single-step Device Descriptor read did not complete.\n", stderr );
	}

	return ( result );
}

// --

S32
Legacy_EHSET( void )
{
	struct SignalSemaphore singleton;
	struct MsgPort *events;
	struct Message *message;
	struct USB2_PortPath path;

	USB2_ID id;
	PTR registration;
	U64 attached;
	S32 locked;
	S32 result;

	InitSemaphore( &singleton );

	singleton.ss_Link.ln_Name = "USB2Legacy EHSET arm";

	Forbid();

	locked = ! FindSemaphore( singleton.ss_Link.ln_Name );

	if ( locked )
	{
		AddSemaphore( &singleton );
	}

	Permit();

	if ( ! locked )
	{
		fputs( "An EHSET test is already armed.\n", stderr );

		return ( FALSE );
	}

	result = FALSE;

	events = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! events )
	{
		fputs( "Could not allocate the EHSET notification port.\n", stderr );

		goto bailout;
	}

	registration = USB2_Notify_Add( USBNT_Function, events );

	if ( registration )
	{
		id = WaitForFixture( events, &path, &attached );

		if ( id )
		{
			printf( "EHSET fixture found on root port %u. Waiting 15 seconds before the descriptor read.\n",
				(unsigned) path.Ports[0] );

			fflush( stdout );

			if ( WaitForSetup( events, id, attached + EHSET_SETUP_DELAY ) )
			{
				result = ReadFixtureDescriptor( id, &path );
			}
		}

		USB2_Notify_Remove( registration );

		while ( ( message = GetMsg( events ) ) )
		{
			ReplyMsg( message );
		}
	}
	else
	{
		fputs( "Could not subscribe to EHSET attachment notifications.\n", stderr );
	}

	FreeSysObject( ASOT_PORT, events );

bailout:

	RemSemaphore( &singleton );

	return ( result );
}

// --
