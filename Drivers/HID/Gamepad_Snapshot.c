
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
	struct USB2_GamepadCollection collection;

	PTR record;
	U8 *out;
	U32 size;
	U32 record_size;
	S32 caps;
	S32 extended;

	out = buffer;
	size = 0;
	caps = tag == USB2Tag_Attr_HIDGamepadCaps;
	extended = tag == USB2Tag_Attr_HIDGamepadCollections;
	record_size = extended ? sizeof( collection ) :
		( caps ? sizeof( struct USB2_GamepadCaps ) : sizeof( struct USB2_GamepadState ) );

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for( node = Header_Head( &usbbase->usb_HID_Gamepads ); node; node = Node_Next( node ) )
	{
		rn = node->un_Data;

		if ( ( ( ! extended ) && ( ! rn->LegacyGamepad ) ) || ( ( id ) && ( id != rn->Gamepad.InterfaceID ) ) )
		{
			continue;
		}

		if ( ( out ) && ( capacity >= record_size ) )
		{
			if ( extended )
			{
				MEM_SET( &collection, 0, sizeof( collection ) );

				collection.Collection = rn->Collection;
				MEM_COPY( &rn->GamepadCaps, &collection.Caps, sizeof( collection.Caps ) );
				MEM_COPY( &rn->Gamepad, &collection.State, sizeof( collection.State ) );
				record = &collection;
			}
			else
			{
				if ( caps )
				{
					collection.Caps = rn->GamepadCaps;
					collection.Caps.Flags |= rn->HIDData->GamepadPID;
				}

				record = caps ? (PTR) &collection.Caps : (PTR) &rn->Gamepad;
			}

			MEM_COPY( record, out, record_size );

			out += record_size;
			capacity -= record_size;
		}

		size += record_size;

		if ( ( id ) && ( ! extended ) )
		{
			break;
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
