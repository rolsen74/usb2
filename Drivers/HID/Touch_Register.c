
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
HID_Touch_Register( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	if ( rn->TouchNode.un_Data )
	{
		return;
	}

	rn->TouchHistory = MEM_ALLOCVEC( sizeof( *rn->TouchHistory ) * HID_TOUCH_HISTORY, FALSE );

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	if ( ! rn->TouchNode.un_Data )
	{
		rn->TouchSnapshot.InterfaceID = rn->HIDData->StartMsg->Interface->IFC_ID;
		rn->TouchSnapshot.Collection = rn->Collection;
		rn->TouchNode.un_Data = rn;

		NODE_ADDTAIL( &usbbase->usb_HID_Touches, &rn->TouchNode );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --
