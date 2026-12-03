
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

#define TOUCH_COUNT 0x000d0054
#define TOUCH_TIP 0x000d0042
#define TOUCH_CONFIDENCE 0x000d0047
#define TOUCH_CONTACT_ID 0x000d0051
#define TOUCH_SCAN_TIME 0x000d0056

// --

SEC_CODE static void
CollectContact( struct HID_ReportNode *rn, struct HID_TouchContact *contact, U32 counted )
{
	struct HID_TouchFrame *frame;
	struct USB2_HIDTouchContact *sample;

	frame = &rn->Touch_Frame;

	if ( ( ! contact->HasTip ) || ( ( counted ) && ( ! frame->Remaining ) ) )
	{
		return;
	}

	if ( counted )
	{
		frame->Remaining--;
	}

	if ( frame->Count < USB2_HID_TOUCH_MAX_CONTACTS )
	{
		sample = &frame->Contacts[frame->Count++];
		sample->ID = contact->ID;
		sample->X = contact->X;
		sample->Y = contact->Y;
		sample->RangeX = contact->RangeX;
		sample->RangeY = contact->RangeY;
		sample->Flags = ( contact->Down ? USB2_HID_TOUCH_DOWN : 0 ) |
			( contact->Confident ? USB2_HID_TOUCH_CONFIDENT : 0 );
	}
	else
	{
		frame->Truncated = TRUE;
	}

	if ( ( ! contact->Down ) || ( ! contact->Confident ) )
	{
		return;
	}

	frame->Active = TRUE;

	if ( ( ! contact->RangeX ) || ( ! contact->RangeY ) )
	{
		return;
	}

	if ( ( rn->Buttons & 1 ) ? ( contact->ID == rn->Touch_ID ) :
		( ( ! rn->Touch_Blocked ) && ( ! frame->Primary.Down ) ) )
	{
		frame->Primary = *contact;
	}
}

// --

SEC_CODE static void
FinishFrame( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	struct HID_TouchFrame *frame;
	struct HID_TouchContact *contact;

	frame = &rn->Touch_Frame;
	contact = &frame->Primary;

	if ( contact->Down )
	{
		rn->Touch_ID = contact->ID;
		rn->Pointer_X = contact->X;
		rn->Pointer_Y = contact->Y;
		rn->Pointer_RangeX = contact->RangeX;
		rn->Pointer_RangeY = contact->RangeY;

		HID_Touch_Adjust( usbbase, rn );

		Input_Pointer_Position( usbbase, rn, FALSE, 1 );

		HID_Mouse_Button( usbbase, rn, 0, TRUE );
	}
	else if ( rn->Buttons & 1 )
	{
		Input_Pointer_Position( usbbase, rn, FALSE, 0 );

		HID_Mouse_Button( usbbase, rn, 0, FALSE );

		// An already-held second finger must not start a new click.
		rn->Touch_Blocked = frame->Active;
	}

	if ( ! frame->Active )
	{
		rn->Touch_Blocked = FALSE;
	}
}

// --

SEC_CODE void
Touch_Data( struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq )
{
	struct HID_BitNode *bn;
	struct HID_TouchFrame *frame;
	struct HID_TouchContact contact;

	U8 *data;
	U32 id;
	U32 index;
	U32 count;
	U32 counted;
	U32 scan_time;
	U32 has_scan_time;
	U32 finger;
	U32 has_tip;
	U32 interrupted;
	U32 usage;
	U32 buttons;
	U32 button;
	U32 button_report;

	data = ioreq->req_Public.io_Data;
	id = ( rn->HIDData->NumberedInput ) ? data[0] : 0;
	frame = &rn->Touch_Frame;
	count = 0;
	counted = FALSE;
	scan_time = 0;
	has_scan_time = FALSE;
	finger = 0;
	has_tip = FALSE;
	button_report = FALSE;
	buttons = rn->TouchPadButtons;

	// Frame fields can follow the finger collections in the report.
	for ( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		if ( ( bn->ReportID != id ) || ( ( bn->Flags & 7 ) != 2 ) )
		{
			continue;
		}

		for ( index = 0; index < bn->BitCount; index++ )
		{
			usage = Report_Get_Usage( bn, index, FALSE );

			if ( ( usage == TOUCH_COUNT ) && ( ! bn->Touch_Finger ) )
			{
				count = Report_Read_Value( usbbase, ioreq, bn, index, FALSE );

				counted = TRUE;
			}
			else if ( ( usage == TOUCH_SCAN_TIME ) && ( ! bn->Touch_Finger ) )
			{
				scan_time = Report_Read_Value( usbbase, ioreq, bn, index, FALSE );

				has_scan_time = TRUE;
			}

			if ( usage == TOUCH_TIP )
			{
				has_tip = TRUE;
			}
			else if ( ( rn->UsageID == HID_USAGE_TOUCH_PAD ) && ( ! bn->Touch_Finger ) &&
				( usage >= 0x00090001 ) && ( usage <= 0x00090005 ) )
			{
				button = 1U << ( usage - 0x00090001 );
				button_report = TRUE;

				if ( Report_Read_Value( usbbase, ioreq, bn, index, FALSE ) )
				{
					buttons |= button;
				}
				else
				{
					buttons &= ~button;
				}
			}
		}
	}

	if ( button_report )
	{
		rn->TouchPadButtons = buttons;

		// Native touchpads use Button 1 for the pad and 2/3 for external left/right.
		HID_Mouse_Button( usbbase, rn, 0, buttons & 3 );

		HID_Mouse_Button( usbbase, rn, 1, buttons & 4 );

		HID_Mouse_Button( usbbase, rn, 3, buttons & 8 );

		HID_Mouse_Button( usbbase, rn, 4, buttons & 16 );
	}

	if ( ( ! has_tip ) || ( ( rn->TouchContactMaximum ) && ( count > rn->TouchContactMaximum ) ) )
	{
		return;
	}

	// A zero-count report from a different scan cannot finish the pending frame.
	interrupted = ( counted ) && ( ! count ) && ( frame->Remaining ) &&
		( ( frame->ReportID != id ) ||
		  ( ( has_scan_time ) && ( frame->HasScanTime ) && ( frame->ScanTime != scan_time ) ) );

	if ( interrupted )
	{
		MEM_SET( frame, 0, sizeof( *frame ) );

		return;
	}

	if ( ( counted ) && ( ! count ) && ( rn->TouchHybrid ) && ( ! frame->Remaining ) )
	{
		return;
	}

	if ( ( ! counted ) || ( count ) || ( ! frame->Remaining ) )
	{
		MEM_SET( frame, 0, sizeof( *frame ) );

		frame->Remaining = count;
		frame->ReportID = id;
		frame->ScanTime = scan_time;
		frame->HasScanTime = has_scan_time;
	}

	MEM_SET( &contact, 0, sizeof( contact ) );

	contact.Confident = TRUE;

	for ( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		if ( ( bn->ReportID != id ) || ( ( bn->Flags & 7 ) != 2 ) )
		{
			continue;
		}

		if ( bn->Touch_Finger != finger )
		{
			CollectContact( rn, &contact, counted );

			MEM_SET( &contact, 0, sizeof( contact ) );

			finger = bn->Touch_Finger;
			contact.ID = finger;
			contact.Confident = TRUE;
		}

		for ( index = 0; index < bn->BitCount; index++ )
		{
			usage = Report_Get_Usage( bn, index, FALSE );

			switch ( usage )
			{
				case 0x00010030: // X
					if ( ! contact.RangeX )
					{
						contact.X = Report_Read_Axis( usbbase, ioreq, bn, index, &contact.RangeX );
					}
					break;

				case 0x00010031: // Y
					if ( ! contact.RangeY )
					{
						contact.Y = Report_Read_Axis( usbbase, ioreq, bn, index, &contact.RangeY );
					}
					break;

				case TOUCH_TIP:
					contact.Down = Report_Read_Value( usbbase, ioreq, bn, index, FALSE ) != 0;

					contact.HasTip = TRUE;
					break;

				case TOUCH_CONFIDENCE:
					contact.Confident = Report_Read_Value( usbbase, ioreq, bn, index, FALSE ) != 0;

					break;

				case TOUCH_CONTACT_ID:
					contact.ID = Report_Read_Value( usbbase, ioreq, bn, index, FALSE );

					break;
			}
		}
	}

	CollectContact( rn, &contact, counted );

	if ( ( counted ) && ( frame->Remaining ) )
	{
		rn->TouchHybrid = TRUE;
	}
	else
	{
		HID_Touch_Publish( usbbase, rn );

		if ( rn->UsageID == HID_USAGE_TOUCH_PAD )
		{
			HID_TouchPad_Frame( usbbase, rn );
		}
		else
		{
			FinishFrame( usbbase, rn );
		}
	}
}

// --
