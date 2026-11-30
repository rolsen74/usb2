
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

SEC_CODE U32
HID_Gamepad_Snapshot( struct USBBase *usbbase, USB2_ID id, U32 tag, PTR buffer, U32 capacity )
{
	struct HID_ReportNode *rn;
	struct USB2_Node *node;

	PTR record;
	U8 *out;
	U32 size;
	U32 record_size;
	S32 caps;

	out = buffer;
	size = 0;
	caps = tag == USB2Tag_Attr_HIDGamepadCaps;
	record_size = caps ? sizeof( struct USB2_GamepadCaps ) : sizeof( struct USB2_GamepadState );

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for( node = Header_Head( &usbbase->usb_HID_Gamepads ); node; node = Node_Next( node ) )
	{
		rn = node->un_Data;

		if ( ( id ) && ( id != rn->Gamepad.InterfaceID ) )
		{
			continue;
		}

		if ( ( out ) && ( capacity >= record_size ) )
		{
			record = caps ? (PTR) &rn->GamepadCaps : (PTR) &rn->Gamepad;

			MEM_COPY( record, out, record_size );

			out += record_size;
			capacity -= record_size;
		}

		size += record_size;

		if ( id )
		{
			break;
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
