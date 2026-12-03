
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
Input_Mouse_Scroll( struct USBBase *usbbase, struct HID_ReportNode *rn, S32 v, S32 horizontal )
{
struct InputEvent *Event;
struct IOStdReq *ioreq;

S64 delta;

	TASK_NAME_ENTER( "Input_Mouse_Scroll" );

	// --

	if ( v )
	{
		delta = - (S64) v;

		Event = & rn->Input_Event;
		Event->ie_NextEvent	= NULL;
		Event->ie_Class		= IECLASS_MOUSEWHEEL;
		Event->ie_SubClass	= 0;
		Event->ie_Code		= 0;
		Event->ie_Qualifier	= usbbase->usb_HID_Qualifiers;
		delta = MIN( MAX( delta, INT16_MIN ), INT16_MAX );
		Event->ie_X			= horizontal ? delta : 0;
		Event->ie_Y			= horizontal ? 0 : delta;

		ioreq = & rn->Input_IOReq;
		ioreq->io_Command	= IND_WRITEEVENT;
		ioreq->io_Data		= Event;
		ioreq->io_Length	= sizeof( struct InputEvent );

		IO_DO( ioreq );
	}

	// --

	TASK_NAME_LEAVE();
}

// --
