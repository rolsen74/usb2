
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "Master.h"
#include <devices/usb2defaults.h>

// --

static void
__myProcess_Entry ( void )
{
	struct MasterStartMsg * tm;
	struct USB2_TaskNode *tn;
	struct Task *task;
	struct Task *			parent;
	struct intern *			in;
	struct ExecIFace *		IExec;
	struct USBBase *		usbbase;
	struct USB2_NotificationPrefs alerts;

	U32 volume;
	U32 unit;
	U32 *level;

	// --

	TASK_NAME_ENTER ( "__myProcess_LaunchDrivers" );

	IExec	= USB2_GetExecIFace ();
	tm		= (PTR)( IExec->FindTask ( NULL )->tc_UserData );
	usbbase = tm->usbbase;
	parent	= tm->Parent;
	in		= usbbase->usb_Master_Intern;

	Master_ReplyStart( IExec, tm, TRUE );

	USB2_LoadDevicePrefs( usbbase );

	SEMAPHORE_OBTAIN( &usbbase->usb_AHIPlaybackVolumeLock );

	for( unit = 0; unit < USB2_AHI_UNIT_COUNT; unit++ )
	{
		level = unit ? &usbbase->usb_AHIUnitLevels[unit - 1] : &usbbase->usb_AHIPlaybackVolume;

		volume = __atomic_load_n( level, __ATOMIC_RELAXED );

		if ( ( volume & ~USB2_AHI_PLAYBACK_MUTED ) > USB2_AHI_PLAYBACK_VOLUME_FULL )
		{
			volume = USB2_ReadAHIUnitLevel( usbbase->usb_IDOS, unit );

			__atomic_store_n( level, volume, __ATOMIC_RELAXED );
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_AHIPlaybackVolumeLock );

	USB2_ReadNotificationPrefs( usbbase->usb_IDOS, IExec, &alerts );

	USB2_Set_Device_Alerts( usbbase, &alerts, 0 );

#ifdef DRV_HID
	HID_Set_NumLock( usbbase, USB2_ReadNumLock( usbbase->usb_IDOS ), FALSE );

	HID_Set_CapsLock( usbbase, USB2_ReadCapsLock( usbbase->usb_IDOS ), FALSE );
#endif

	SEMAPHORE_OBTAIN( &usbbase->usb_Task_Semaphore );

	usbbase->usb_WorkerPromotionReady = TRUE;

	for ( tn = Header_Head( &usbbase->usb_Task_Header ); tn; tn = Node_Next( tn ) )
	{
		IExec->Disable();

		task = tn->tn_TaskAdr;

		if ( ( task ) && ( task->tc_Node.ln_Type == NT_TASK ) && ( tn->tn_State == TASK_State_Running ) )
		{
			IExec->Signal( task, SIGBREAKF_CTRL_E );
		}

		IExec->Enable();
	}

	SEMAPHORE_RELEASE( &usbbase->usb_Task_Semaphore );

	// Master must be free to service driver start commands during the scan.
	if ( __myProcess_ScanDriverDir( usbbase ) )
	{
		SEMAPHORE_OBTAIN ( &usbbase->usb_FDriver_Semaphore );

		usbbase->usb_ClassesReady = TRUE;

		SEMAPHORE_RELEASE ( &usbbase->usb_FDriver_Semaphore );

		USB2_Bind_Enumerated ( usbbase );

		__myProcess_LoadPCIDrivers( usbbase );

		USB2_FullBoot_Complete( usbbase, TRUE );
	}
	else
	{
		USB2_FullBoot_Complete( usbbase, FALSE );
	}

	IExec->Disable ();

	in->LauncherRunning = FALSE;

	IExec->Signal ( parent, SIGBREAKF_CTRL_D );

	TASK_NAME_LEAVE ();

	IExec->Enable ();
}

// --

SEC_CODE static void
__myProcess_LaunchDrivers ( struct USBBase * usbbase, struct intern * in )
{
	struct MasterStartMsg msg;
	struct USB2_Signal	  sig;
	struct DOSIFace *	  IDOS;

	sig.sig_StructID = 0;

	if ( TASK_ALLOCSIGNAL ( &sig ) )
	{
		IDOS = usbbase->usb_IDOS;

		msg.usbbase = usbbase;
		msg.Parent	= TASK_FIND ();
		msg.Result	= MASTER_START_PENDING;
		msg.Mask	= sig.sig_Signal_Mask;

		in->LauncherRunning = TRUE;

		if ( IDOS->CreateNewProcTags ( NP_Name, "Universal Serial Bus - Launcher", NP_Child, TRUE, NP_Priority, 1, NP_StackSize,
									   1024 * 32, NP_Entry, __myProcess_Entry, NP_UserData, &msg, TAG_END ) )
		{
			do
			{
				TASK_WAIT( msg.Mask );
			}
			while ( msg.Result == MASTER_START_PENDING );
		}
		else
		{
			in->LauncherRunning = FALSE;

			USBERROR ( "__myProcess_LaunchDrivers : Process error" );

			USB2_FullBoot_Complete ( usbbase, FALSE );
		}

		TASK_FREESIGNAL ( &sig );
	}
	else
	{
		USBERROR ( "__myProcess_LaunchDrivers : Signal error" );

		USB2_FullBoot_Complete ( usbbase, FALSE );
	}
}

// --
