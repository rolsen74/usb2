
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

SEC_CODE void
HID_TouchPad_Frame( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	struct USB2_HIDTouchContact *contact;
	struct HID_TouchFrame *frame;

	U32 ids[2];
	U32 index;
	U32 count;
	S32 x;
	S32 y;

	frame = &rn->Touch_Frame;
	count = 0;
	x = 0;
	y = 0;

	for ( index = 0; index < frame->Count; index++ )
	{
		contact = &frame->Contacts[index];

		if ( ( ( contact->Flags & ( USB2_HID_TOUCH_DOWN | USB2_HID_TOUCH_CONFIDENT ) ) !=
			( USB2_HID_TOUCH_DOWN | USB2_HID_TOUCH_CONFIDENT ) ) ||
			( contact->RangeX <= 1 ) || ( contact->RangeY <= 1 ) )
		{
			continue;
		}

		if ( count == 2 )
		{
			count = 0;
			break;
		}

		ids[count++] = contact->ID;
		x += ( (U64) contact->X * 1024 ) / ( contact->RangeX - 1 );
		y += ( (U64) contact->Y * 1024 ) / ( contact->RangeY - 1 );
	}

	if ( count == 2 )
	{
		x /= 2;
		y /= 2;
	}

	if ( ( count ) && ( count == rn->TouchPadCount ) &&
		( ( count == 1 ) ? ( ids[0] == rn->TouchPadID[0] ) :
			( ( ids[0] == rn->TouchPadID[0] ) && ( ids[1] == rn->TouchPadID[1] ) ) ||
			( ( ids[0] == rn->TouchPadID[1] ) && ( ids[1] == rn->TouchPadID[0] ) ) ) )
	{
		if ( count == 1 )
		{
			Input_Mouse_Move( usbbase, rn, x - rn->TouchPadX, y - rn->TouchPadY );
		}
		else
		{
			rn->TouchPadCarryX += x - rn->TouchPadX;
			rn->TouchPadCarryY += y - rn->TouchPadY;

			Input_Mouse_Scroll( usbbase, rn, rn->TouchPadCarryX / 32, TRUE );

			Input_Mouse_Scroll( usbbase, rn, rn->TouchPadCarryY / 32, FALSE );

			rn->TouchPadCarryX %= 32;
			rn->TouchPadCarryY %= 32;
		}
	}
	else
	{
		rn->TouchPadCarryX = 0;
		rn->TouchPadCarryY = 0;
	}

	for ( index = 0; ( index < count ) && ( index < sizeof( ids ) / sizeof( ids[0] ) ); index++ )
	{
		rn->TouchPadID[index] = ids[index];
	}

	rn->TouchPadCount = count;
	rn->TouchPadX = x;
	rn->TouchPadY = y;
}

// --
