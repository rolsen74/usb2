
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "Master.h"

// --

SEC_CODE static U32
Alert_Modes( const struct USBBase *usbbase )
{
	return ( usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_ADDED] |
		usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_REMOVED] );
}

// --

SEC_CODE void
USB2_Queue_Device_Alert( struct USBBase *usbbase, U32 command, U16 vendor, U16 product )
{
	struct ExecIFace *IExec;
	struct intern *in;
	struct DeviceAlert *alert;

	U32 index;
	U32 event;

	IExec = usbbase->usb_IExec;
	event = ( command == USBNC_Adding ) ? USB2_NOTIFY_ADDED : USB2_NOTIFY_REMOVED;

	IExec->Disable();

	in = usbbase->usb_Master_Intern;

	if ( ( in ) && ( usbbase->usb_FullBootState == USB2_FullBoot_Ready ) &&
		( usbbase->usb_NotificationPrefs.Mode[event] ) && ( usbbase->usb_Master_Task.tn_TaskAdr ) &&
		( ! usbbase->usb_Master_Task.tn_Parent ) )
	{
		// Keep recent events if a hub is unplugged while a sound is playing.
		if ( in->AlertCount == DEVICE_ALERT_CAPACITY )
		{
			in->AlertHead = ( in->AlertHead + 1 ) % DEVICE_ALERT_CAPACITY;
			in->AlertCount--;
		}

		index = ( in->AlertHead + in->AlertCount ) % DEVICE_ALERT_CAPACITY;
		alert = &in->Alerts[index];
		alert->VendorID = vendor;
		alert->ProductID = product;
		alert->Added = ( event == USB2_NOTIFY_ADDED );
		in->AlertCount++;

		IExec->Signal( usbbase->usb_Master_Task.tn_TaskAdr, SIGBREAKF_CTRL_D );
	}

	IExec->Enable();
}

// --

SEC_CODE void
USB2_Set_Device_Alerts( struct USBBase *usbbase, const struct USB2_NotificationPrefs *prefs, U32 legacy )
{
	struct ExecIFace *IExec;
	struct intern *in;

	IExec = usbbase->usb_IExec;

	IExec->Forbid();

	if ( prefs )
	{
		IExec->CopyMem( prefs, &usbbase->usb_NotificationPrefs, sizeof( *prefs ) );
	}
	else
	{
		usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_ADDED] = legacy;
		usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_REMOVED] = legacy;
	}

	in = usbbase->usb_Master_Intern;

	if ( ( in ) && ( ! Alert_Modes( usbbase ) ) )
	{
		in->AlertCount = 0;
	}

	if ( usbbase->usb_Master_Task.tn_TaskAdr )
	{
		IExec->Signal( usbbase->usb_Master_Task.tn_TaskAdr, SIGBREAKF_CTRL_D );
	}

	IExec->Permit();
}

// --

SEC_CODE U32
USB2_Get_Device_Alerts( struct USBBase *usbbase, struct USB2_NotificationPrefs *prefs )
{
	struct ExecIFace *IExec;

	U32 modes;

	IExec = usbbase->usb_IExec;

	IExec->Forbid();

	if ( prefs )
	{
		MEM_COPY( &usbbase->usb_NotificationPrefs, prefs, sizeof( *prefs ) );
	}

	modes = Alert_Modes( usbbase );

	IExec->Permit();

	return ( modes );
}

// --

SEC_CODE static void
Device_Alert_Entry( void )
{
	struct ExecIFace *IExec;
	struct USBBase *usbbase;
	struct intern *in;
	struct Task *self;
	struct DeviceAlert alert;
	struct DesktopAlerts desktop;

	U32 settings;
	U32 event;
	U32 enabled;
	S32 available;
	char path[USB2_NOTIFY_PATH_SIZE];

	IExec = USB2_GetExecIFace();

	self = IExec->FindTask( NULL );

	usbbase = self->tc_UserData;
	in = usbbase->usb_Master_Intern;

	MISC_SETPROCWINDOW( -1 );

	MEM_SET( &desktop, 0, sizeof( desktop ) );

	IExec->Disable();

	in->AlertTask = self;

	IExec->Enable();

	for ( ;; )
	{
		IExec->Disable();

		enabled = usbbase->usb_Master_Task.tn_Parent ? 0 : Alert_Modes( usbbase );
		available = ( enabled ) && ( in->AlertCount );
		settings = 0;

		if ( available )
		{
			alert = in->Alerts[in->AlertHead];
			in->AlertHead = ( in->AlertHead + 1 ) % DEVICE_ALERT_CAPACITY;
			in->AlertCount--;
			event = alert.Added ? USB2_NOTIFY_ADDED : USB2_NOTIFY_REMOVED;
			settings = usbbase->usb_NotificationPrefs.Mode[event];

			if ( settings & USB2_NOTIFY_SOUND )
			{
				MEM_COPY( usbbase->usb_NotificationPrefs.SoundPath[event], path, sizeof( path ) );
			}
		}

		IExec->Enable();

		if ( ( ! enabled ) || ( IExec->SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) )
		{
			break;
		}

		if ( ! available )
		{
			if ( IExec->Wait( SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D ) & SIGBREAKF_CTRL_C )
			{
				break;
			}

			continue;
		}

		if ( settings & USB2_NOTIFY_DESKTOP )
		{
			Master_Show_Device_Alert( IExec, &desktop, &alert );
		}

		if ( ( settings & USB2_NOTIFY_SOUND ) && ( ! Master_Play_Device_Alert( IExec, alert.Added, path ) ) )
		{
			break;
		}
	}

	Master_Close_Desktop_Alerts( IExec, &desktop );

	IExec->Disable();

	in->AlertTask = NULL;
	in->AlertRunning = FALSE;

	IExec->Signal( usbbase->usb_Master_Task.tn_TaskAdr, SIGBREAKF_CTRL_D );

	IExec->Enable();
}

// --

SEC_CODE void
Master_Service_Device_Alerts( struct USBBase *usbbase, struct intern *in )
{
	struct ExecIFace *IExec;

	S32 start;

	IExec = usbbase->usb_IExec;
	start = FALSE;

	IExec->Disable();

	if ( ( in->Stopping ) || ( ! Alert_Modes( usbbase ) ) )
	{
		if ( in->AlertTask )
		{
			IExec->Signal( in->AlertTask, SIGBREAKF_CTRL_C );
		}
	}
	else if ( in->AlertCount )
	{
		if ( ! in->AlertRunning )
		{
			start = TRUE;
			in->AlertRunning = TRUE;
		}
		else if ( in->AlertTask )
		{
			IExec->Signal( in->AlertTask, SIGBREAKF_CTRL_D );
		}
	}

	IExec->Enable();

	// AHI can use a USB sound card, so Master must remain free to service it.
	if ( ( start ) && ( ! usbbase->usb_IDOS->CreateNewProcTags( NP_Name, "USB2 Device Alerts", NP_Child, TRUE,
		NP_StackSize, 32 * 1024, NP_Entry, Device_Alert_Entry, NP_UserData, usbbase, TAG_END ) ) )
	{
		in->AlertRunning = FALSE;
	}
}

// --
