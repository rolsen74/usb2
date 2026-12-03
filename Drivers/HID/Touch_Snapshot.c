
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
HID_Touch_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity, U32 history )
{
	struct HID_ReportNode *rn;
	struct USB2_Node *node;
	struct USB2_HIDTouchFrame *frame;

	U8 *out;
	U32 size;
	U32 first;
	U32 count;
	U32 index;

	out = buffer;
	size = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_Touches ); node; node = Node_Next( node ) )
	{
		rn = node->un_Data;

		if ( ( id ) && ( id != rn->TouchSnapshot.InterfaceID ) )
		{
			continue;
		}

		count = history ? rn->TouchHistoryCount : 1;
		first = ( rn->TouchHistoryNext + HID_TOUCH_HISTORY - rn->TouchHistoryCount ) % HID_TOUCH_HISTORY;

		for ( index = 0; index < count; index++ )
		{
			if ( ( out ) && ( capacity >= sizeof( *frame ) ) )
			{
				frame = history ? &rn->TouchHistory[( first + index ) % HID_TOUCH_HISTORY] : &rn->TouchSnapshot;

				MEM_COPY( frame, out, sizeof( *frame ) );

				out += sizeof( *frame );
				capacity -= sizeof( *frame );
			}

			size += sizeof( *frame );
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
