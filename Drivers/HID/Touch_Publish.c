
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
HID_Touch_Publish( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	struct USB2_HIDTouchFrame *snapshot;
	struct HID_TouchFrame *frame;

	snapshot = &rn->TouchSnapshot;
	frame = &rn->Touch_Frame;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	if ( ! ++snapshot->Sequence )
	{
		snapshot->Sequence = 1;
	}

	snapshot->ScanTime = frame->ScanTime;
	snapshot->Count = frame->Count;
	snapshot->Flags = ( frame->Truncated ? USB2_HID_TOUCH_TRUNCATED : 0 ) |
		( frame->HasScanTime ? USB2_HID_TOUCH_HAS_SCAN_TIME : 0 );

	MEM_COPY( frame->Contacts, snapshot->Contacts, sizeof( snapshot->Contacts ) );

	if ( rn->TouchHistory )
	{
		MEM_COPY( snapshot, &rn->TouchHistory[rn->TouchHistoryNext], sizeof( *snapshot ) );
		rn->TouchHistoryNext = ( rn->TouchHistoryNext + 1 ) % HID_TOUCH_HISTORY;
		rn->TouchHistoryCount = MIN( rn->TouchHistoryCount + 1, HID_TOUCH_HISTORY );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --

// --
