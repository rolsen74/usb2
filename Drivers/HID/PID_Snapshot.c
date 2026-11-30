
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
HID_PID_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity )
{
	struct USB2_PIDReport report;
	struct USB2_Node *node;
	struct HIDData *hd;

	U8 *out;
	U32 size;
	U32 number;
	U32 type;
	U32 length;

	out = buffer;
	size = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_PID ); node; node = Node_Next( node ) )
	{
		hd = node->un_Data;

		if ( ( id ) && ( id != hd->PID_Interface ) )
		{
			continue;
		}

		for ( number = 0; number < 256; number++ )
		{
			for ( type = USB2_PID_OUTPUT; type <= USB2_PID_FEATURE; type++ )
			{
				length = HID_PID_Length( hd, number, type );

				if ( ! length )
				{
					continue;
				}

				if ( ( out ) && ( capacity >= sizeof( report ) ) )
				{
					MEM_SET( &report, 0, sizeof( report ) );

					report.InterfaceID = hd->PID_Interface;
					report.Length = length;
					report.ReportID = number;
					report.ReportType = type;

					MEM_COPY( &report, out, sizeof( report ) );

					out += sizeof( report );
					capacity -= sizeof( report );
				}

				size += sizeof( report );
			}
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
