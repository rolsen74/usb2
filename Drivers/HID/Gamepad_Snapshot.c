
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
HID_Gamepad_Snapshot( struct USBBase *usbbase, PTR buffer, U32 capacity )
{
	struct USB2_Node *node;

	U8 *out;
	U32 size;

	out = buffer;
	size = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for( node = Header_Head( &usbbase->usb_HID_Gamepads ); node; node = Node_Next( node ) )
	{
		if ( ( out ) && ( capacity >= sizeof( struct USB2_GamepadState ) ) )
		{
			MEM_COPY( node->un_Data, out, sizeof( struct USB2_GamepadState ) );

			out += sizeof( struct USB2_GamepadState );
			capacity -= sizeof( struct USB2_GamepadState );
		}

		size += sizeof( struct USB2_GamepadState );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
