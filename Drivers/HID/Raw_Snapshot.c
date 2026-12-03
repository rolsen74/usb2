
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
HID_Raw_Length( struct HIDData *hd, U8 id, U8 type, U32 write )
{
	struct HID_ReportLayout *layout;
	struct HID_ReportNode *owner;

	U32 kind;

	if ( ( type < USB2_HID_REPORT_INPUT ) || ( type > USB2_HID_REPORT_FEATURE ) )
	{
		return ( 0 );
	}

	kind = type - USB2_HID_REPORT_INPUT;
	layout = hd->Layouts[id];

	if ( ( ! layout ) || ( ( type == USB2_HID_REPORT_OUTPUT ) && ( layout->PIDSampleDefinition ) ) )
	{
		return ( 0 );
	}

	owner = layout->Owner[kind];

	if ( ( ! owner ) || ( owner->Ignored ) )
	{
		return ( 0 );
	}

	// Protect reports used by a stack worker and the touchpad mode selector.
	if ( ( write ) && ( ( type == USB2_HID_REPORT_INPUT ) || ( ( type == USB2_HID_REPORT_FEATURE ) && ( layout->TouchModeSize ) ) ||
		( ( owner->TaskName ) && ( owner->Pointer_Data != HID_Gamepad_Data ) ) ) )
	{
		return ( 0 );
	}

	return ( ( layout->Bits[kind] + 7 ) / 8 );
}

// --

SEC_CODE U32
HID_Raw_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity )
{
	struct USB2_HIDReport report;
	struct USB2_Node *node;
	struct HIDData *hd;
	struct HID_ReportNode *owner;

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
			for ( type = USB2_HID_REPORT_INPUT; type <= USB2_HID_REPORT_FEATURE; type++ )
			{
				length = HID_Raw_Length( hd, number, type, FALSE );

				if ( ! length )
				{
					continue;
				}

				if ( ( out ) && ( capacity >= sizeof( report ) ) )
				{
					owner = hd->Layouts[number]->Owner[type - USB2_HID_REPORT_INPUT];

					report.InterfaceID = hd->PID_Interface;
					report.Collection = owner->Collection;
					report.Usage = owner->UsageID;
					report.Length = length;
					report.ReportID = number;
					report.ReportType = type;
					report.Flags = HID_Raw_Length( hd, number, type, TRUE ) ? USB2_HID_REPORT_WRITABLE : 0;

					if ( ( type == USB2_HID_REPORT_INPUT ) && ( hd->Layouts[number]->HasPIDState ) )
					{
						report.Flags |= USB2_HID_REPORT_PID_STATE;
					}

					MEM_COPY( &report, out, sizeof( report ) );

					out += sizeof( report );
					capacity -= sizeof( report );
				}

				size += sizeof( report );
			}
		}

		if ( id )
		{
			break;
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --

SEC_CODE U32
HID_Raw_Descriptor( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity )
{
	struct USB2_Node *node;
	struct HIDData *hd;

	U32 size;

	if ( ! id )
	{
		return ( 0 );
	}

	size = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_PID ); node; node = Node_Next( node ) )
	{
		hd = node->un_Data;

		if ( hd->PID_Interface == id )
		{
			if ( hd->Driver_Mode == HID_DMode_Report )
			{
				size = hd->ReportSize;

				if ( ( buffer ) && ( size ) && ( capacity >= size ) )
				{
					MEM_COPY( hd->ReportBuffer, buffer, size );
				}
			}

			break;
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
