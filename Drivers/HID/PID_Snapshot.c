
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

SEC_CODE U32
HID_PID_Pools( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity )
{
	struct USB2_PIDPool pool;
	struct HID_ReportLayout *layout;
	struct USB2_Node *node;
	struct HIDData *hd;

	U8 *out;
	U32 size;
	U32 number;
	U32 length;

	if ( ! id )
	{
		return ( 0 );
	}

	out = buffer;
	size = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_PID ); node; node = Node_Next( node ) )
	{
		hd = node->un_Data;

		if ( id != hd->PID_Interface )
		{
			continue;
		}

		if ( hd->Layouts[0] )
		{
			// A report descriptor that uses IDs must number every report.
			for ( number = 1; ( number < 256 ) && ( ! hd->Layouts[number] ); number++ )
			{
			}

			if ( number < 256 )
			{
				break;
			}
		}

		for ( number = 0; number < 256; number++ )
		{
			length = HID_PID_Length( hd, number, USB2_PID_FEATURE );
			layout = hd->Layouts[number];

			if ( ( ! length ) || ( layout->PIDPoolAmbiguous ) ||
				( ! ( layout->PIDPoolSize[0] | layout->PIDPoolSize[1] | layout->PIDPoolSize[2] | layout->PIDPoolSize[3] ) ) )
			{
				continue;
			}

			if ( ( out ) && ( capacity >= sizeof( pool ) ) )
			{
				MEM_SET( &pool, 0, sizeof( pool ) );
				MEM_COPY( layout->PIDPoolOffset, pool.BitOffset, sizeof( pool.BitOffset ) );
				MEM_COPY( layout->PIDPoolSize, pool.BitSize, sizeof( pool.BitSize ) );

				pool.ReportID = number;
				pool.Length = length;

				MEM_COPY( &pool, out, sizeof( pool ) );

				out += sizeof( pool );
				capacity -= sizeof( pool );
			}

			size += sizeof( pool );
		}

		break;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
