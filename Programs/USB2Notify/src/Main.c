
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "USB2DesktopAlert.h"
#include <interfaces/application.h>
#include <libraries/application.h>

// --

struct DesktopAlerts
{
	struct Library *Base;
	struct ApplicationIFace *Interface;
	uint32 ID;
	struct MsgPort *Port;
};

// --

static void
Reply_Application_Messages( struct ExecIFace *IExec, struct DesktopAlerts *desktop )
{
	struct Message *message;

	if ( desktop->Port )
	{
		while ( ( message = IExec->GetMsg( desktop->Port ) ) )
		{
			IExec->ReplyMsg( message );
		}
	}
}

// --

static void
Close_Desktop_Alerts( struct ExecIFace *IExec, struct DesktopAlerts *desktop )
{
	if ( desktop->ID )
	{
		Reply_Application_Messages( IExec, desktop );

		desktop->Interface->UnregisterApplication( desktop->ID, TAG_END );

		desktop->ID = 0;
		desktop->Port = NULL;
	}

	if ( desktop->Interface )
	{
		IExec->DropInterface( (APTR) desktop->Interface );

		desktop->Interface = NULL;
	}

	if ( desktop->Base )
	{
		IExec->CloseLibrary( desktop->Base );

		desktop->Base = NULL;
	}
}

// --

static int32
Open_Desktop_Alerts( struct ExecIFace *IExec, struct DesktopAlerts *desktop )
{
	desktop->Base = IExec->OpenLibrary( "application.library", 53 );

	if ( ! desktop->Base )
	{
		IExec->DebugPrintF( "USB2 Notify: application.library could not be opened.\n" );

		return ( FALSE );
	}

	desktop->Interface = (APTR) IExec->GetInterface( desktop->Base, "application", 2, NULL );

	if ( desktop->Interface )
	{
		desktop->ID = desktop->Interface->RegisterApplication( "USB2", REGAPP_Hidden, TRUE,
			REGAPP_NoIcon, TRUE, TAG_END );

		if ( desktop->ID )
		{
			desktop->Interface->GetApplicationAttrs( desktop->ID, APPATTR_Port, &desktop->Port, TAG_END );

			return ( TRUE );
		}
	}

	Close_Desktop_Alerts( IExec, desktop );

	IExec->DebugPrintF( "USB2 Notify: application registration failed.\n" );

	return ( FALSE );
}

// --

static char *
Append_Text( char *dest, const char *text )
{
	while ( *text )
	{
		*dest++ = *text++;
	}

	*dest = 0;

	return ( dest );
}

// --

static void
Show_Desktop_Alert( struct ExecIFace *IExec, struct DesktopAlerts *desktop, const struct DeviceAlert *alert )
{
	static const char hex[] = "0123456789ABCDEF";

	char title[DEVICE_ALERT_NAME_SIZE + sizeof( "Inserted " )];
	char text[DEVICE_ALERT_NAME_SIZE + sizeof( " (0000:0000)" )];
	char *end;
	uint32 index;
	uint32 shift;
	uint32 result;

	if ( ( ! desktop->ID ) && ( ! Open_Desktop_Alerts( IExec, desktop ) ) )
	{
		return;
	}

	end = Append_Text( title, alert->Added ? "Inserted " : "Removed " );

	Append_Text( end, alert->Device[0] ? alert->Device : "USB device" );

	// Ringhio's documented title limit includes the action prefix.
	title[64] = 0;

	end = Append_Text( text, alert->Driver[0] ? alert->Driver : "USB device" );
	*end++ = ' ';

	end[0] = '(';
	end[5] = ':';
	end[10] = ')';
	end[11] = 0;

	for ( index = 0; index < 4; index++ )
	{
		shift = ( 3 - index ) * 4;
		end[1 + index] = hex[( alert->VendorID >> shift ) & 15];
		end[6 + index] = hex[( alert->ProductID >> shift ) & 15];
	}

	Reply_Application_Messages( IExec, desktop );

	result = desktop->Interface->Notify( desktop->ID, APPNOTIFY_Title, title, APPNOTIFY_Text, text, TAG_END );

	if ( result != APPNOTIFY_OK_MSGQUEUED )
	{
		IExec->DebugPrintF( "USB2 Notify: Ringhio returned %lu for %s.\n", result, text );
	}
}

// --

int
main( int argc, char **argv )
{
	struct DesktopAlerts desktop;
	struct USB2DesktopAlert *alert;
	struct Message *message;
	struct MsgPort *port;
	struct Task *self;

	desktop.Base = NULL;
	desktop.Interface = NULL;
	desktop.ID = 0;
	desktop.Port = NULL;

	if ( ( argc != 2 ) || ( strcmp( argv[1], USB2_DESKTOP_ALERT_ARGUMENT ) ) )
	{
		return ( RETURN_FAIL );
	}

	self = IExec->FindTask( NULL );

	port = self->tc_UserData;

	if ( ( ! port ) || ( port != IExec->FindPort( USB2_DESKTOP_ALERT_PORT ) ) )
	{
		return ( RETURN_FAIL );
	}

	for ( ;; )
	{
		message = IExec->GetMsg( port );

		if ( message )
		{
			if ( message->mn_ReplyPort )
			{
				IExec->ReplyMsg( message );
			}
			else if ( message->mn_Length == sizeof( *alert ) )
			{
				alert = (APTR) message;

				Show_Desktop_Alert( IExec, &desktop, &alert->Alert );

				IExec->FreeSysObject( ASOT_MESSAGE, message );
			}

			continue;
		}

		// Let a burst share the registration without giving the port a task pointer.
		IDOS->Delay( TICKS_PER_SECOND / 5 );

		if ( port->mp_MsgList.lh_Head->ln_Succ )
		{
			continue;
		}

		Close_Desktop_Alerts( IExec, &desktop );

		IExec->Forbid();

		if ( ! port->mp_MsgList.lh_Head->ln_Succ )
		{
			IExec->RemPort( port );

			IExec->Permit();

			break;
		}

		IExec->Permit();
	}

	IExec->FreeSysObject( ASOT_PORT, port );

	return ( RETURN_OK );
}

// --
