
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
HID_Touch_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity )
{
	struct HID_ReportNode *rn;
	struct USB2_Node *node;

	U8 *out;
	U32 size;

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

		if ( ( out ) && ( capacity >= sizeof( rn->TouchSnapshot ) ) )
		{
			MEM_COPY( &rn->TouchSnapshot, out, sizeof( rn->TouchSnapshot ) );

			out += sizeof( rn->TouchSnapshot );
			capacity -= sizeof( rn->TouchSnapshot );
		}

		size += sizeof( rn->TouchSnapshot );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
