
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"

// --

// Caller holds the HID semaphore. Each keyboard worker owns its LED requests.
SEC_CODE void
HID_NumLock_Notify( struct USBBase *usbbase, struct HID_ReportNode *source )
{
	struct USB2_Node *node;
	struct HID_ReportNode *rn;
	struct ExecIFace *IExec;

	IExec = usbbase->usb_IExec;

	for ( node = Header_Head( &usbbase->usb_HID_Keyboards ); node; node = Node_Next( node ) )
	{
		rn = node->un_Data;

		if ( rn != source )
		{
			// A worker handoff changes the signal target with interrupts disabled.
			IExec->Disable();

			IExec->Signal( rn->TaskAdr, SIGBREAKF_CTRL_D );

			IExec->Enable();
		}
	}
}

// --

SEC_CODE void
HID_Set_NumLock( struct USBBase *usbbase, U32 mode, S32 live )
{
	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	if ( ( live ) || ( ! usbbase->usb_HID_NumLockLive ) )
	{
		usbbase->usb_HID_NumLockMode = mode;
		usbbase->usb_HID_NumLockLive = live;

		if ( mode != USB2_NUMLOCK_TOGGLE )
		{
			usbbase->usb_HID_NumLock = ( mode == USB2_NUMLOCK_ON );

			HID_NumLock_Notify( usbbase, NULL );
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --

SEC_CODE void
HID_NumLock_LED( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	U16 previous;
	U16 leds;

	previous = rn->Keyboard_LEDs;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	leds = ( previous & ~HID_LED_NumLock ) | ( usbbase->usb_HID_NumLock ? HID_LED_NumLock : 0 );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	if ( leds != previous )
	{
		rn->Keyboard_LEDs = leds;

		USB_Send_LED( usbbase, rn, leds );
	}
}

// --
