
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

SEC_CODE void
Master_Close_Desktop_Alerts( struct ExecIFace *IExec, struct DesktopAlerts *desktop )
{
	if ( desktop->ID )
	{
		desktop->Interface->UnregisterApplication( desktop->ID, TAG_END );

		desktop->ID = 0;
	}

	if ( desktop->Interface )
	{
		IExec->DropInterface( (PTR) desktop->Interface );

		desktop->Interface = NULL;
	}

	if ( desktop->Base )
	{
		IExec->CloseLibrary( desktop->Base );

		desktop->Base = NULL;
	}
}

// --

SEC_CODE static S32
Open_Desktop_Alerts( struct ExecIFace *IExec, struct DesktopAlerts *desktop )
{
	desktop->Base = IExec->OpenLibrary( "application.library", 53 );

	if ( ! desktop->Base )
	{
		return ( FALSE );
	}

	desktop->Interface = (PTR) IExec->GetInterface( desktop->Base, "application", 2, NULL );

	if ( desktop->Interface )
	{
		desktop->ID = desktop->Interface->RegisterApplication( "USB2", REGAPP_Hidden, TRUE,
			REGAPP_NoIcon, TRUE, TAG_END );

		if ( desktop->ID )
		{
			return ( TRUE );
		}
	}

	Master_Close_Desktop_Alerts( IExec, desktop );

	return ( FALSE );
}

// --

SEC_CODE void
Master_Show_Device_Alert( struct ExecIFace *IExec, struct DesktopAlerts *desktop, const struct DeviceAlert *alert )
{
	static const char hex[] = "0123456789ABCDEF";

	char text[] = "USB device 0000:0000";
	U32 index;
	U32 shift;

	if ( ( ! desktop->ID ) && ( ! Open_Desktop_Alerts( IExec, desktop ) ) )
	{
		return;
	}

	for ( index = 0; index < 4; index++ )
	{
		shift = ( 3 - index ) * 4;
		text[11 + index] = hex[( alert->VendorID >> shift ) & 15];
		text[16 + index] = hex[( alert->ProductID >> shift ) & 15];
	}

	desktop->Interface->Notify( desktop->ID, APPNOTIFY_Title, alert->Added ? "USB device connected" :
		"USB device removed", APPNOTIFY_Text, text, TAG_END );
}

// --
