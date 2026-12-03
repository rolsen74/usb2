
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

#define TOUCH_COORD_MAX 65535U

SEC_CODE U32
HID_Touch_Calibration( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size, S32 write )
{
	struct USB2_HIDTouchCalibration calibration;
	struct HID_ReportNode *rn;
	struct USB2_Node *node;

	U32 result;

	if ( ( ! id ) || ( ! buffer ) || ( size != sizeof( calibration ) ) )
	{
		return ( 0 );
	}

	if ( write )
	{
		MEM_COPY( buffer, &calibration, sizeof( calibration ) );

		if ( ( calibration.MinimumX >= calibration.MaximumX ) || ( calibration.MaximumX > TOUCH_COORD_MAX ) ||
			( calibration.MinimumY >= calibration.MaximumY ) || ( calibration.MaximumY > TOUCH_COORD_MAX ) ||
			( calibration.Rotation > 3 ) )
		{
			return ( 0 );
		}
	}

	result = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_Touches ); node; node = Node_Next( node ) )
	{
		rn = node->un_Data;

		if ( ( rn->TouchSnapshot.InterfaceID != id ) || ( rn->UsageID != HID_USAGE_TOUCH_SCREEN ) )
		{
			continue;
		}

		result = sizeof( calibration );

		if ( write )
		{
			MEM_COPY( &calibration, &rn->HIDData->TouchCalibration, sizeof( calibration ) );
		}
		else
		{
			MEM_COPY( &rn->HIDData->TouchCalibration, buffer, sizeof( calibration ) );
		}

		break;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( result );
}

// --

SEC_CODE static U32
AdjustAxis( U32 value, U32 range, U32 minimum, U32 maximum )
{
	U32 normalized;

	normalized = ( (U64) value * TOUCH_COORD_MAX ) / ( range - 1 );
	normalized = MIN( MAX( normalized, minimum ), maximum );

	return ( ( ( normalized - minimum ) * TOUCH_COORD_MAX ) / ( maximum - minimum ) );
}

// --

SEC_CODE void
HID_Touch_Adjust( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	struct USB2_HIDTouchCalibration calibration;

	U32 x;
	U32 y;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	MEM_COPY( &rn->HIDData->TouchCalibration, &calibration, sizeof( calibration ) );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	if ( ( rn->Pointer_RangeX <= 1 ) || ( rn->Pointer_RangeY <= 1 ) ||
		( calibration.MaximumX <= calibration.MinimumX ) || ( calibration.MaximumY <= calibration.MinimumY ) ||
		( ( ! calibration.Rotation ) && ( ! calibration.MinimumX ) && ( ! calibration.MinimumY ) &&
		  ( calibration.MaximumX == TOUCH_COORD_MAX ) && ( calibration.MaximumY == TOUCH_COORD_MAX ) ) )
	{
		return;
	}

	x = AdjustAxis( rn->Pointer_X, rn->Pointer_RangeX, calibration.MinimumX, calibration.MaximumX );

	y = AdjustAxis( rn->Pointer_Y, rn->Pointer_RangeY, calibration.MinimumY, calibration.MaximumY );

	switch ( calibration.Rotation )
	{
		case 1:
			rn->Pointer_X = TOUCH_COORD_MAX - y;
			rn->Pointer_Y = x;
			break;
		case 2:
			rn->Pointer_X = TOUCH_COORD_MAX - x;
			rn->Pointer_Y = TOUCH_COORD_MAX - y;
			break;
		case 3:
			rn->Pointer_X = y;
			rn->Pointer_Y = TOUCH_COORD_MAX - x;
			break;
		default:
			rn->Pointer_X = x;
			rn->Pointer_Y = y;
			break;
	}

	rn->Pointer_RangeX = TOUCH_COORD_MAX + 1;
	rn->Pointer_RangeY = TOUCH_COORD_MAX + 1;
}

// --
