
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

SEC_CODE void
HID_Gamepad_Release( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	if ( ! rn->Gamepad.InterfaceID )
	{
		return;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	NODE_REMNODE( &usbbase->usb_HID_Gamepads, &rn->GamepadNode );

	rn->Gamepad.InterfaceID = 0;

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --
