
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
Input_Mouse_Button( struct USBBase *usbbase, struct IOStdReq *ioreq, struct InputEvent *Event, U16 code )
{
	TASK_NAME_ENTER( "Input_Mouse_Button" );

	// --
	Event->ie_NextEvent	= NULL;
	Event->ie_Class		= IECLASS_RAWMOUSE;
	Event->ie_SubClass	= 0;
	Event->ie_Code		= code;
	Event->ie_Qualifier	= usbbase->usb_HID_Qualifiers;
	Event->ie_X			= 0;
	Event->ie_Y			= 0;

	ioreq->io_Command	= IND_ADDEVENT;
	ioreq->io_Data		= Event;
	ioreq->io_Length	= sizeof( struct InputEvent );

	IO_DO( ioreq );

	// --

	TASK_NAME_LEAVE();
}

// --
