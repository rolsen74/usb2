
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Bridge.h"

// --

struct USB2IFace *IUSB2;
struct CamdIFace *ICamd;

static const char Version[] __attribute__((used)) = "$VER: USB2CAMD 1.0 (29.11.2026)";

// --

static void
Scan( struct CamdSession **sessions, struct MsgPort *ioport, S32 signal )
{
	struct USB2_Interface ifc;
	struct CamdSession *session;

	U32 index;

	for( index = 0; ; index++ )
	{
		if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_Audio, USB2Tag_Find_SubClass, MIDI_SUBCLASS,
			USB2Tag_Find_Index, index, USB2Tag_Find_SeeClaimed, TRUE, USB2Tag_Find_Copy, & ifc, TAG_END ) != & ifc )
		{
			break;
		}

		for( session = *sessions; session; session = session->Next )
		{
			if ( session->ID == ifc.IFC_ID )
			{
				break;
			}
		}

		if ( ! session )
		{
			session = Camd_Open( & ifc, ioport, signal );

			if ( session )
			{
				session->Next = *sessions;
				*sessions = session;
			}
		}
	}
}

// --

static void
Run( struct MsgPort *notifyport, struct MsgPort *ioport, S32 signal )
{
	struct CamdSession *sessions;
	struct CamdSession **entry;
	struct CamdSession *session;
	struct USB2_NotifyMessage *message;

	BOOL scan;
	U32 mask;

	sessions = NULL;
	scan = TRUE;

	Printf( "USB2CAMD waiting for USB MIDI 1.0 devices. Press Ctrl-C to stop.\n" );

	for( ;; )
	{
		while( ( message = (PTR) GetMsg( notifyport ) ) )
		{
			scan |= ( message->nm_Command == USBNC_Adding );

			ReplyMsg( (PTR) message );
		}

		// Retire disconnected sessions before opening ports with the same names.
		entry = & sessions;

		while( ( session = *entry ) )
		{
			if ( Camd_Pump( session ) )
			{
				entry = & session->Next;
			}
			else
			{
				*entry = session->Next;

				Printf( "USB2CAMD removing ports for %s.\n", session->Name );

				Camd_Close( session );
			}
		}

		if ( scan )
		{
			Scan( & sessions, ioport, signal );

			scan = FALSE;

			continue;
		}

		mask = SIGBREAKF_CTRL_C | ( 1UL << signal ) |
			( 1UL << notifyport->mp_SigBit ) | ( 1UL << ioport->mp_SigBit );

		for( session = sessions; session; session = session->Next )
		{
			mask |= session->Reg->Stack_MsgPortBit;
		}

		if ( Wait( mask ) & SIGBREAKF_CTRL_C )
		{
			break;
		}
	}

	while( ( session = sessions ) )
	{
		sessions = session->Next;

		Camd_Close( session );
	}
}

// --

int
main( void )
{
	struct MsgPort *ioport;
	struct MsgPort *notifyport;
	struct IORequest *request;
	struct Library *camd;
	struct Message *message;

	PTR notify;
	S32 signal;
	S32 result;

	ioport = NULL;
	notifyport = NULL;
	request = NULL;
	notify = NULL;
	signal = -1;
	result = RETURN_FAIL;

	camd = OpenLibrary( "camd.library", 0 );

	if ( ! camd )
	{
		FPrintf( ErrorOutput(), "USB2CAMD needs camd.library.\n" );

		goto bailout;
	}

	ICamd = (PTR) GetInterface( camd, "main", 1, NULL );

	if ( ! ICamd )
	{
		FPrintf( ErrorOutput(), "USB2CAMD could not open the CAMD main interface.\n" );

		goto bailout;
	}

	ioport = AllocSysObjectTags( ASOT_PORT, TAG_END );

	notifyport = AllocSysObjectTags( ASOT_PORT, TAG_END );

	signal = AllocSignal( -1 );

	if ( ( ! ioport ) || ( ! notifyport ) || ( signal < 0 ) )
	{
		FPrintf( ErrorOutput(), "USB2CAMD could not allocate message ports or signals.\n" );

		goto bailout;
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), ASOIOR_ReplyPort, ioport, TAG_END );

	if ( ! request )
	{
		goto bailout;
	}

	if ( OpenDevice( "usb2.device", 0, request, 0 ) )
	{
		FPrintf( ErrorOutput(), "USB2CAMD needs a running USB2 stack (usb2.device).\n" );

		goto bailout;
	}

	IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

	if ( ! IUSB2 )
	{
		FPrintf( ErrorOutput(), "USB2CAMD could not open the USB2 main interface.\n" );

		CloseDevice( request );

		goto bailout;
	}

	notify = USB2_Notify_Add( USBNT_Interface, notifyport );

	if ( notify )
	{
		Run( notifyport, ioport, signal );

		USB2_Notify_Remove( notify );

		while( ( message = GetMsg( notifyport ) ) )
		{
			ReplyMsg( message );
		}

		result = RETURN_OK;
	}
	else
	{
		FPrintf( ErrorOutput(), "USB2CAMD could not subscribe to USB interface changes.\n" );
	}

	DropInterface( (PTR) IUSB2 );

	CloseDevice( request );

bailout:
	FreeSysObject( ASOT_IOREQUEST, request );

	FreeSysObject( ASOT_PORT, notifyport );

	FreeSysObject( ASOT_PORT, ioport );

	if ( signal >= 0 )
	{
		FreeSignal( signal );
	}

	if ( ICamd )
	{
		DropInterface( (PTR) ICamd );
	}

	if ( camd )
	{
		CloseLibrary( camd );
	}

	return ( result );
}

// --
