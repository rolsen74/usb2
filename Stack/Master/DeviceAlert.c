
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
Alert_Modes ( const struct USBBase * usbbase )
{
	return ( usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_ADDED] | usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_REMOVED] );
}

// --

SEC_CODE static void
Copy_Name ( char * dest, const char * name )
{
	U32 index;

	for ( index = 0; ( index < DEVICE_ALERT_NAME_SIZE - 1 ) && ( name[index] ); index++ )
	{
		dest[index] = name[index];
	}

	dest[index] = 0;
}

// --

SEC_CODE static void
Copy_Product ( const struct RealFunctionNode * fn, char * dest )
{
	const U8 * descriptor;

	U32 offset;
	U32 length;
	U32 used;
	U16 code;

	descriptor = (const U8 *)fn->fkt_DeviceStr;
	used	   = 0;

	if ( ( descriptor ) && ( fn->fkt_DeviceStrLen >= 2 ) )
	{
		length = descriptor[0];

		if ( length <= (U32)fn->fkt_DeviceStrLen )
		{
			for ( offset = 2; ( offset + 1 < length ) && ( used < DEVICE_ALERT_NAME_SIZE - 1 ); offset += 2 )
			{
				code		 = descriptor[offset] | ( (U16)descriptor[offset + 1] << 8 );
				dest[used++] = ( ( code >= 32 && code < 127 ) || ( code >= 160 && code <= 255 ) ) ? code : '?';
			}
		}
	}

	dest[used] = 0;
}

// --

// The stack lock protects the function until the alert owns its snapshot.
SEC_CODE static void
Queue_Alert ( struct USBBase * usbbase, const struct RealFunctionNode * fn, U32 event, const char * title )
{
	struct ExecIFace *	 IExec;
	struct intern *		 in;
	struct DeviceAlert * alert;

	U32 index;

	IExec = usbbase->usb_IExec;

	IExec->Disable ();

	in = usbbase->usb_Master_Intern;

	if ( ( in ) && ( ! in->AlertsStopping ) && ( usbbase->usb_FullBootState == USB2_FullBoot_Ready )
		 && ( usbbase->usb_NotificationPrefs.Mode[event] ) && ( usbbase->usb_Master_Task.tn_TaskAdr )
		 && ( ! usbbase->usb_Master_Task.tn_Parent ) )
	{
		// Keep recent events if a hub is unplugged while a sound is playing.
		if ( in->AlertCount == DEVICE_ALERT_CAPACITY )
		{
			in->AlertHead = ( in->AlertHead + 1 ) % DEVICE_ALERT_CAPACITY;
			in->AlertCount--;
		}

		index			 = ( in->AlertHead + in->AlertCount ) % DEVICE_ALERT_CAPACITY;
		alert			 = &in->Alerts[index];
		alert->VendorID	 = LE_SWAP16 ( fn->fkt_DeviceDescriptor->VendorID );
		alert->ProductID = LE_SWAP16 ( fn->fkt_DeviceDescriptor->DeviceID );
		alert->Added	 = ( event == USB2_NOTIFY_ADDED );

		Copy_Product ( fn, alert->Device );

		Copy_Name ( alert->Driver, title );

		in->AlertCount++;

		IExec->Signal ( usbbase->usb_Master_Task.tn_TaskAdr, SIGBREAKF_CTRL_D );
	}

	IExec->Enable ();
}

// --

SEC_CODE void
USB2_Alert_Device_Added ( struct USBBase * usbbase, struct RealFunctionNode * fn )
{
	struct USB2_DriverNode * driver;
	const char *			 title;
	const char *			 candidate;

	SEMAPHORE_OBTAIN ( &usbbase->usb_Bind_Semaphore );

	SEMAPHORE_OBTAIN ( &usbbase->usb_LockSemaphore );

	if ( ( ! fn->fkt_AlertAdded ) && ( ! fn->fkt_Detach ) && ( ! fn->fkt_FreeMe ) )
	{
		title = fn->fkt_AlertDriver;

		if ( ! title[0] )
		{
			for ( driver = Header_Head ( &usbbase->usb_Bind_Header ); driver; driver = Node_Next ( driver ) )
			{
				candidate = driver->dn_Message.rdm_Public.ClassTitle;

				if ( ( driver->dn_Function == fn ) && ( ! driver->dn_Detach ) && ( ! driver->dn_FreeMe ) && ( candidate )
					 && ( candidate[0] ) )
				{
					title = candidate;

					break;
				}
			}
		}

		fn->fkt_AlertAdded = TRUE;

		Queue_Alert ( usbbase, fn, USB2_NOTIFY_ADDED, title );
	}

	SEMAPHORE_RELEASE ( &usbbase->usb_LockSemaphore );

	SEMAPHORE_RELEASE ( &usbbase->usb_Bind_Semaphore );
}

// --

SEC_CODE void
USB2_Alert_Device_Removed ( struct USBBase * usbbase, struct RealFunctionNode * fn )
{
	// Detach may win the race with the initial driver bind.
	if ( ! fn->fkt_AlertAdded )
	{
		fn->fkt_AlertAdded = TRUE;

		Queue_Alert ( usbbase, fn, USB2_NOTIFY_ADDED, fn->fkt_AlertDriver );
	}

	Queue_Alert ( usbbase, fn, USB2_NOTIFY_REMOVED, fn->fkt_AlertDriver );
}

// --

SEC_CODE void
USB2_Alert_Driver_Bound ( struct RealFunctionNode * fn, const char * title )
{
	if ( ( ! fn->fkt_AlertDriver[0] ) && ( title ) && ( title[0] ) )
	{
		Copy_Name ( fn->fkt_AlertDriver, title );
	}
}

// --

SEC_CODE void
USB2_Set_Device_Alerts ( struct USBBase * usbbase, const struct USB2_NotificationPrefs * prefs, U32 legacy )
{
	struct ExecIFace * IExec;
	struct intern *	   in;

	IExec = usbbase->usb_IExec;

	IExec->Forbid ();

	if ( prefs )
	{
		IExec->CopyMem ( prefs, &usbbase->usb_NotificationPrefs, sizeof ( *prefs ) );
	}
	else
	{
		usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_ADDED]	 = legacy;
		usbbase->usb_NotificationPrefs.Mode[USB2_NOTIFY_REMOVED] = legacy;
	}

	in = usbbase->usb_Master_Intern;

	if ( ( in ) && ( ! Alert_Modes ( usbbase ) ) )
	{
		in->AlertCount = 0;
	}

	if ( usbbase->usb_Master_Task.tn_TaskAdr )
	{
		IExec->Signal ( usbbase->usb_Master_Task.tn_TaskAdr, SIGBREAKF_CTRL_D );
	}

	IExec->Permit ();
}

// --

SEC_CODE U32
USB2_Get_Device_Alerts ( struct USBBase * usbbase, struct USB2_NotificationPrefs * prefs )
{
	struct ExecIFace * IExec;

	U32 modes;

	IExec = usbbase->usb_IExec;

	IExec->Forbid ();

	if ( prefs )
	{
		MEM_COPY ( &usbbase->usb_NotificationPrefs, prefs, sizeof ( *prefs ) );
	}

	modes = Alert_Modes ( usbbase );

	IExec->Permit ();

	return ( modes );
}

// --

SEC_CODE void
USB2_Stop_Device_Alerts ( struct USBBase * usbbase )
{
	struct ExecIFace * IExec;
	struct intern *	   in;

	IExec = usbbase->usb_IExec;

	IExec->Disable ();

	in = usbbase->usb_Master_Intern;

	if ( in )
	{
		in->AlertsStopping = TRUE;
		in->AlertCount	   = 0;

		if ( in->AlertTask )
		{
			IExec->Signal ( in->AlertTask, SIGBREAKF_CTRL_C );
		}
	}

	IExec->Enable ();
}

// --

SEC_CODE static void
Device_Alert_Entry ( void )
{
	struct ExecIFace * IExec;
	struct USBBase *   usbbase;
	struct intern *	   in;
	struct Task *	   self;
	struct DeviceAlert alert;

	U32	 settings;
	U32	 event;
	S32	 available;
	char path[USB2_NOTIFY_PATH_SIZE];

	IExec = USB2_GetExecIFace ();

	self = IExec->FindTask ( NULL );

	usbbase = self->tc_UserData;
	in		= usbbase->usb_Master_Intern;

	MISC_SETPROCWINDOW ( -1 );

	IExec->Disable ();

	in->AlertTask = self;

	IExec->Enable ();

	for ( ;; )
	{
		IExec->Disable ();

		if ( ( in->AlertsStopping ) || ( usbbase->usb_Master_Task.tn_Parent ) || ( ! Alert_Modes ( usbbase ) )
			 || ( IExec->SetSignal ( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) )
		{
			IExec->Enable ();

			break;
		}

		available = ( in->AlertCount != 0 );
		settings  = 0;

		if ( available )
		{
			MEM_COPY ( &in->Alerts[in->AlertHead], &alert, sizeof ( alert ) );

			in->AlertHead = ( in->AlertHead + 1 ) % DEVICE_ALERT_CAPACITY;
			in->AlertCount--;
			event	 = alert.Added ? USB2_NOTIFY_ADDED : USB2_NOTIFY_REMOVED;
			settings = usbbase->usb_NotificationPrefs.Mode[event];

			if ( settings & USB2_NOTIFY_SOUND )
			{
				MEM_COPY ( usbbase->usb_NotificationPrefs.SoundPath[event], path, sizeof ( path ) );
			}
		}

		IExec->Enable ();

		if ( ! available )
		{
			if ( IExec->Wait ( SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D ) & SIGBREAKF_CTRL_C )
			{
				break;
			}

			continue;
		}

		if ( settings & USB2_NOTIFY_DESKTOP )
		{
			Master_Show_Device_Alert ( usbbase, &alert );
		}

		if ( ( settings & USB2_NOTIFY_SOUND ) && ( ! Master_Play_Device_Alert ( IExec, alert.Added, path ) ) )
		{
			break;
		}
	}

	IExec->Disable ();

	in->AlertTask = NULL;
	IExec->Enable ();
}

// --

SEC_CODE void
Master_Service_Device_Alerts ( struct USBBase * usbbase, struct intern * in )
{
	struct ExecIFace * IExec;

	S32 start;

	IExec = usbbase->usb_IExec;
	start = FALSE;

	IExec->Disable ();

	if ( ( in->Stopping ) || ( in->AlertsStopping ) || ( ! Alert_Modes ( usbbase ) ) )
	{
		if ( in->AlertTask )
		{
			IExec->Signal ( in->AlertTask, SIGBREAKF_CTRL_C );
		}
	}
	else if ( in->AlertCount )
	{
		if ( ( ! in->AlertRunning ) && ( in->AlertDeathSignal >= 0 ) )
		{
			start			 = TRUE;
			in->AlertRunning = TRUE;
		}
		else if ( in->AlertTask )
		{
			IExec->Signal ( in->AlertTask, SIGBREAKF_CTRL_D );
		}
	}

	IExec->Enable ();

	// AHI can use a USB sound card, so Master must remain free to service it.
	if ( ( start )
		 && ( ! usbbase->usb_IDOS->CreateNewProcTags (					   //
			 NP_Name, "USB2 Device Alerts",								   //
			 NP_Child, TRUE,											   //
			 NP_StackSize, 1024 * 32,									   //
			 NP_Entry, Device_Alert_Entry,								   //
			 NP_UserData, usbbase,										   //
			 NP_NotifyOnDeathSigTask, usbbase->usb_Master_Task.tn_TaskAdr, //
			 NP_NotifyOnDeathSignalBit, in->AlertDeathSignal,			   //
			 TAG_END ) ) )
	{
		in->AlertRunning = FALSE;

		IExec->DebugPrintF ( "USB2 Notify: could not start the alert worker.\n" );
	}
}

// --
