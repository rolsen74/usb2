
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
HID_Touch_Release( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	if ( ! rn->TouchNode.un_Data )
	{
		return;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	NODE_REMNODE( &usbbase->usb_HID_Touches, &rn->TouchNode );

	rn->TouchNode.un_Data = NULL;

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --
