
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"
#include "PID.h"

// --

SEC_CODE void
HID_Touch_Setup( struct USBBase *usbbase, struct HIDData *hd )
{
	struct HID_ReportLayout *layout;
	struct HID_ReportNode *rn;

	U8 *data;
	U32 id;
	U32 length;
	U32 offset;
	U32 index;
	U32 maximum;
	U32 native_pad;

	native_pad = FALSE;

	for ( rn = Header_Head( &hd->Reports ); rn; rn = Node_Next( rn ) )
	{
		native_pad |= ( rn->UsageID == HID_USAGE_TOUCH_PAD ) && ( rn->Running );
	}

	for ( id = 0; id < 256; id++ )
	{
		layout = hd->Layouts[id];

		if ( ( ! layout ) || ( layout->TouchFeatureAmbiguous ) || ( ( ! layout->TouchMaximumSize ) && ( ( ! native_pad ) || ( ! layout->TouchModeSize ) ) ) )
		{
			continue;
		}

		length = ( layout->Bits[HID_Report_Feature] + 7 ) / 8;

		data = MEM_ALLOCVEC( length, TRUE );

		if ( ! data )
		{
			continue;
		}

		SEMAPHORE_OBTAIN( &hd->Semaphore );

		if ( ( layout->TouchMaximumSize ) &&
			( HID_PID_Control( usbbase, hd, id, USBHID_REPORTTYPE_FEATURE, TRUE, data, length ) ) )
		{
			maximum = 0;

			for ( index = 0; index < layout->TouchMaximumSize; index++ )
			{
				offset = layout->TouchMaximumOffset + index;

				if ( data[offset / 8] & ( 1U << ( offset & 7 ) ) )
				{
					maximum |= 1U << index;
				}
			}

			if ( maximum )
			{
				layout->Owner[HID_Report_Feature]->TouchContactMaximum = maximum;
			}
		}

		if ( ( native_pad ) && ( layout->TouchModeSize ) &&
			( ( ( layout->PIDGain[HID_Report_Feature - HID_Report_Output].DataFields == 1 ) && ( layout->TouchModeStandalone ) ) ||
			  ( HID_PID_Control( usbbase, hd, id, USBHID_REPORTTYPE_FEATURE, TRUE, data, length ) ) ) )
		{
			if ( id )
			{
				data[0] = id;
			}

			for ( index = 0; index < layout->TouchModeSize; index++ )
			{
				offset = layout->TouchModeOffset + index;
				data[offset / 8] &= ~( 1U << ( offset & 7 ) );

				if ( index < 2 )
				{
					data[offset / 8] |= 1U << ( offset & 7 );
				}
			}

			HID_PID_Control( usbbase, hd, id, USBHID_REPORTTYPE_FEATURE, FALSE, data, length );
		}

		SEMAPHORE_RELEASE( &hd->Semaphore );

		MEM_FREEVEC( data );
	}
}

// --
