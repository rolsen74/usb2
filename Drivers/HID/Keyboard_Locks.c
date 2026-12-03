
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
HID_Keyboard_NotifyLocks( struct USBBase *usbbase, struct HID_ReportNode *source )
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

			HID_Keyboard_NotifyLocks( usbbase, NULL );
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --

SEC_CODE void
HID_Set_CapsLock( struct USBBase *usbbase, U32 mode, S32 live )
{
	struct USB2_Node *node;
	struct HID_ReportNode *rn;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	if ( ( live ) || ( ! usbbase->usb_HID_CapsLockLive ) )
	{
		if ( mode != usbbase->usb_HID_CapsLockMode )
		{
			for ( node = Header_Head( &usbbase->usb_HID_Keyboards ); node; node = Node_Next( node ) )
			{
				rn = node->un_Data;
				rn->CapsLockTapped = FALSE;
			}
		}

		usbbase->usb_HID_CapsLockMode = mode;
		usbbase->usb_HID_CapsLockLive = live;

		if ( mode == USB2_CAPSLOCK_IGNORE )
		{
			usbbase->usb_HID_Qualifiers &= ~IEQUALIFIER_CAPSLOCK;

			HID_Keyboard_NotifyLocks( usbbase, NULL );
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --

SEC_CODE static S32
CapsLockDoubleTap( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	struct IntuitionIFace *intuition;
	struct TimeVal now;

	S32 matched;

	intuition = usbbase->usb_IIntuition;

	if ( ! intuition )
	{
		return ( FALSE );
	}

	usbbase->usb_ITimer->GetUpTime( &now );

	matched = FALSE;

	if ( rn->CapsLockTapped )
	{
		matched = intuition->DoubleClick( rn->CapsLockTap.Seconds, rn->CapsLockTap.Microseconds,
			now.Seconds, now.Microseconds );
	}

	// Match the commodity's rolling comparison with the preceding press.
	rn->CapsLockTap = now;
	rn->CapsLockTapped = TRUE;

	return ( matched );
}

// --

// Caller holds the HID semaphore and calls this only on key-down edges.
SEC_CODE S32
HID_CapsLock_Press( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	if ( ( usbbase->usb_HID_CapsLockMode == USB2_CAPSLOCK_IGNORE ) ||
		( ( usbbase->usb_HID_CapsLockMode == USB2_CAPSLOCK_DOUBLE_TAP ) && ( ! CapsLockDoubleTap( usbbase, rn ) ) ) )
	{
		return ( FALSE );
	}

	usbbase->usb_HID_Qualifiers ^= IEQUALIFIER_CAPSLOCK;
	rn->Keyboard_LEDs = ( rn->Keyboard_LEDs & ~HID_LED_CapsLock ) |
		( ( usbbase->usb_HID_Qualifiers & IEQUALIFIER_CAPSLOCK ) ? HID_LED_CapsLock : 0 );

	HID_Keyboard_NotifyLocks( usbbase, rn );

	return ( TRUE );
}

// --

SEC_CODE void
HID_Keyboard_LockLEDs( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	U16 previous;
	U16 leds;

	previous = rn->Keyboard_LEDs;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	leds = ( previous & ~( HID_LED_NumLock | HID_LED_CapsLock ) ) |
		( usbbase->usb_HID_NumLock ? HID_LED_NumLock : 0 ) |
		( ( usbbase->usb_HID_Qualifiers & IEQUALIFIER_CAPSLOCK ) ? HID_LED_CapsLock : 0 );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	if ( ( ! rn->LED_Initialized ) || ( leds != previous ) )
	{
		rn->LED_Initialized = TRUE;
		rn->Keyboard_LEDs = leds;

		USB_Send_LED( usbbase, rn, leds );
	}
}

// --
