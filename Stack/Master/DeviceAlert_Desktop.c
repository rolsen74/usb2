
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "Master.h"
#include <interfaces/application.h>
#include <libraries/application.h>

// --

struct DesktopAlertMessage
{
	struct Message	   Message;
	struct DeviceAlert Alert;
};

struct DesktopAlerts
{
	struct Library *		  Base;
	struct ApplicationIFace * Interface;
	struct MsgPort *		  Port;

	U32 ID;
};

SEC_RWDATA static struct MsgPort * DesktopPort;
SEC_RWDATA static volatile U32	   DesktopWorkers;

// --

SEC_CODE static void
Reply_Application_Messages ( struct ExecIFace * IExec, struct DesktopAlerts * desktop )
{
	struct Message * message;

	if ( desktop->Port )
	{
		while ( ( message = IExec->GetMsg ( desktop->Port ) ) )
		{
			IExec->ReplyMsg ( message );
		}
	}
}

// --

SEC_CODE static void
Close_Desktop_Alerts ( struct ExecIFace * IExec, struct DesktopAlerts * desktop )
{
	if ( desktop->ID )
	{
		Reply_Application_Messages ( IExec, desktop );

		desktop->Interface->UnregisterApplication ( desktop->ID, TAG_END );

		desktop->ID	  = 0;
		desktop->Port = NULL;
	}

	if ( desktop->Interface )
	{
		IExec->DropInterface ( (PTR)desktop->Interface );

		desktop->Interface = NULL;
	}

	if ( desktop->Base )
	{
		IExec->CloseLibrary ( desktop->Base );

		desktop->Base = NULL;
	}
}

// --

SEC_CODE static S32
Open_Desktop_Alerts ( struct ExecIFace * IExec, struct DesktopAlerts * desktop )
{
	desktop->Base = IExec->OpenLibrary ( "application.library", 53 );

	if ( ! desktop->Base )
	{
		IExec->DebugPrintF ( "USB2 Notify: application.library could not be opened.\n" );

		return ( FALSE );
	}

	desktop->Interface = (PTR)IExec->GetInterface ( desktop->Base, "application", 2, NULL );

	if ( desktop->Interface )
	{
		desktop->ID = desktop->Interface->RegisterApplication ( "USB2", REGAPP_Hidden, TRUE, REGAPP_NoIcon, TRUE, TAG_END );

		if ( desktop->ID )
		{
			desktop->Interface->GetApplicationAttrs ( desktop->ID, APPATTR_Port, &desktop->Port, TAG_END );

			return ( TRUE );
		}
	}

	Close_Desktop_Alerts ( IExec, desktop );

	IExec->DebugPrintF ( "USB2 Notify: application registration failed.\n" );

	return ( FALSE );
}

// --

SEC_CODE static char *
Append_Text ( char * dest, const char * text )
{
	while ( *text )
	{
		*dest++ = *text++;
	}

	*dest = 0;

	return ( dest );
}

// --

SEC_CODE static void
Show_Desktop_Alert ( struct ExecIFace * IExec, struct DesktopAlerts * desktop, const struct DeviceAlert * alert )
{
	static const char hex[] = "0123456789ABCDEF";

	char   title[DEVICE_ALERT_NAME_SIZE + sizeof ( "Inserted " )];
	char   text[DEVICE_ALERT_NAME_SIZE + sizeof ( " (0000:0000)" )];
	char * end;
	U32	   index;
	U32	   shift;
	U32	   result;

	if ( ( ! desktop->ID ) && ( ! Open_Desktop_Alerts ( IExec, desktop ) ) )
	{
		return;
	}

	end = Append_Text ( title, alert->Added ? "Inserted " : "Removed " );

	Append_Text ( end, alert->Device[0] ? alert->Device : "USB device" );

	// Ringhio's documented title limit includes the action prefix.
	title[64] = 0;

	end = Append_Text ( text, alert->Driver[0] ? alert->Driver : "USB device" );

	*end++ = ' ';

	end[0]	= '(';
	end[5]	= ':';
	end[10] = ')';
	end[11] = 0;

	for ( index = 0; index < 4; index++ )
	{
		shift		   = ( 3 - index ) * 4;
		end[1 + index] = hex[( alert->VendorID >> shift ) & 15];
		end[6 + index] = hex[( alert->ProductID >> shift ) & 15];
	}

	Reply_Application_Messages ( IExec, desktop );

	result = desktop->Interface->Notify ( desktop->ID, APPNOTIFY_Title, title, APPNOTIFY_Text, text, TAG_END );

	if ( result != APPNOTIFY_OK_MSGQUEUED )
	{
		IExec->DebugPrintF ( "USB2 Notify: Ringhio returned %lu for %s.\n", result, text );
	}
}

// --

SEC_CODE static S32
Desktop_Entry ( void )
{
	struct DesktopAlerts		 desktop;
	struct DesktopAlertMessage * message;
	struct ExecIFace *			 IExec;
	struct DOSIFace *			 IDOS;
	struct Library *			 DOSBase;
	struct MsgPort *			 port;
	struct Task *				 self;

	desktop = (struct DesktopAlerts){ 0 };
	IDOS	= NULL;

	IExec = USB2_GetExecIFace ();

	self = IExec->FindTask ( NULL );

	port = self->tc_UserData;

	// The detached worker owns its interfaces and never uses the USB base.
	DOSBase = IExec->OpenLibrary ( "dos.library", 53 );

	if ( DOSBase )
	{
		IDOS = (PTR)IExec->GetInterface ( DOSBase, "main", 1, NULL );
	}

	for ( ;; )
	{
		message = (PTR)IExec->GetMsg ( port );

		if ( message )
		{
			Show_Desktop_Alert ( IExec, &desktop, &message->Alert );

			IExec->FreeSysObject ( ASOT_MESSAGE, message );

			continue;
		}

		// Let a burst share the registration without giving the port a task pointer.
		if ( IDOS )
		{
			IDOS->Delay ( TICKS_PER_SECOND / 5 );
		}

		if ( port->mp_MsgList.lh_Head->ln_Succ )
		{
			continue;
		}

		Close_Desktop_Alerts ( IExec, &desktop );

		IExec->Forbid ();

		if ( ! port->mp_MsgList.lh_Head->ln_Succ )
		{
			DesktopPort = NULL;

			IExec->Permit ();

			break;
		}

		IExec->Permit ();
	}

	IExec->FreeSysObject ( ASOT_PORT, port );

	if ( IDOS )
	{
		IExec->DropInterface ( (PTR)IDOS );
	}

	if ( DOSBase )
	{
		IExec->CloseLibrary ( DOSBase );
	}

	// Keep an unloadable module mapped until this process returns to DOS.
	IExec->Forbid ();

	DesktopWorkers--;

	return ( RETURN_OK );
}

// --

SEC_CODE void
Master_Show_Device_Alert ( struct USBBase * usbbase, const struct DeviceAlert * alert )
{
	struct DesktopAlertMessage * message;
	struct ExecIFace *			 IExec;
	struct DOSIFace *			 IDOS;
	struct MsgPort *			 port;
	struct Node *				 node;

	U32 count;

	IExec = usbbase->usb_IExec;
	IDOS  = usbbase->usb_IDOS;

	message = IExec->AllocSysObjectTags ( ASOT_MESSAGE, ASOMSG_Size, sizeof ( *message ), TAG_END );

	if ( ! message )
	{
		return;
	}

	IExec->CopyMem ( alert, &message->Alert, sizeof ( *alert ) );

	IExec->Forbid ();

	port = DesktopPort;

	if ( port )
	{
		count = 0;

		for ( node = port->mp_MsgList.lh_Head; ( node->ln_Succ ) && ( count < USB2_DESKTOP_ALERT_CAPACITY );
			  node = node->ln_Succ )
		{
			count++;
		}

		if ( count < USB2_DESKTOP_ALERT_CAPACITY )
		{
			IExec->PutMsg ( port, &message->Message );

			message = NULL;
		}
	}

	IExec->Permit ();

	if ( port )
	{
		if ( message )
		{
			IExec->FreeSysObject ( ASOT_MESSAGE, message );
		}

		return;
	}

	port = IExec->AllocSysObjectTags ( ASOT_PORT, ASOPORT_AllocSig, FALSE, ASOPORT_Action, PA_IGNORE, ASOPORT_Public, FALSE,
									   TAG_END );

	if ( ! port )
	{
		IExec->FreeSysObject ( ASOT_MESSAGE, message );

		return;
	}

	// The device alert worker is the sole producer and starts the desktop process.
	IExec->Forbid ();

	DesktopPort = port;
	DesktopWorkers++;

	IExec->Permit ();

	IExec->PutMsg ( port, &message->Message );

	if ( IDOS->CreateNewProcTags (			//
			 NP_Name, "USB2 Notifications", //
			 NP_Child, TRUE,				//
			 NP_Cli, TRUE,					//
			 NP_StackSize, 1024 * 32,		//
			 NP_WindowPtr, (PTR)-1,			//
			 NP_Input, 0,					//
			 NP_Output, 0,					//
			 NP_CurrentDir, 0,				//
			 NP_ProgramDir, 0,				//
			 NP_CopyVars, FALSE,			//
			 NP_Entry, Desktop_Entry,		//
			 NP_UserData, port,				//
			 TAG_END ) )
	{
		return;
	}

	IExec->Forbid ();

	DesktopPort = NULL;
	DesktopWorkers--;

	IExec->Permit ();

	IExec->GetMsg ( port );

	IExec->FreeSysObject ( ASOT_MESSAGE, message );

	IExec->FreeSysObject ( ASOT_PORT, port );

	IExec->DebugPrintF ( "USB2 Notify: could not start the desktop process.\n" );
}

// --

SEC_CODE void
USB2_Wait_Desktop_Alerts ( struct DOSIFace * IDOS )
{
	while ( DesktopWorkers )
	{
		IDOS->Delay ( 1 );
	}
}

// --
