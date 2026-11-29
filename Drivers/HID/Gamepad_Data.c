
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
HID_Gamepad_Data( struct USBBase *usbbase, struct HID_ReportNode *rn, struct RealRequest *ioreq )
{
	struct HID_BitNode *bn;
	struct USB2_GamepadState state;

	const U8 *data;
	U32 id;
	U32 usage;
	U32 index;
	U32 axis;
	U32 value;
	U32 range;
	U32 mask;
	S64 hat;

	data = ioreq->req_Public.io_Data;
	id = rn->HIDData->NumberedInput ? data[0] : 0;

	MEM_COPY( &rn->Gamepad, &state, sizeof( state ) );

	for( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		if ( ( bn->ReportID != id ) || ( ! ( bn->Flags & 2 ) ) || ( bn->Flags & 4 ) )
		{
			continue;
		}

		for( index = 0; index < bn->BitCount; index++ )
		{
			usage = Report_Get_Usage( bn, index, TRUE );

			if ( ( usage >= 0x00090001 ) && ( usage <= 0x00090020 ) )
			{
				mask = 1U << ( usage - 0x00090001 );

				value = Report_Read_Value( usbbase, ioreq, bn, index, FALSE );

				state.Buttons = value ? ( state.Buttons | mask ) : ( state.Buttons & ~mask );
			}
			else if ( ( usage >= 0x00010030 ) && ( usage < 0x00010030 + USB2_GAMEPAD_AXES ) )
			{
				axis = usage - 0x00010030;

				value = Report_Read_Axis( usbbase, ioreq, bn, index, &range );

				if ( range > 1 )
				{
					range--;

					while( range > 65535 )
					{
						range >>= 1;
						value >>= 1;
					}

					state.AxisMask |= 1U << axis;
					state.Axes[axis] = (S32) ( ( value * 65535U ) / range ) - 32768;
				}
			}
			else if ( usage == 0x00010039 )
			{
				value = Report_Read_Value( usbbase, ioreq, bn, index, bn->MinLogical < 0 );

				hat = ( ( bn->MinLogical < 0 ) ? (S64) (S32) value : (S64) value ) - bn->MinLogical;
				range = bn->MaxLogical - bn->MinLogical;
				state.Hat = -1;

				if ( ( hat >= 0 ) && ( hat <= range ) )
				{
					if ( range == 7 )
					{
						state.Hat = hat;
					}
					else if ( range == 3 )
					{
						state.Hat = hat * 2;
					}
				}
			}
		}
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	if ( ! state.InterfaceID )
	{
		state.InterfaceID = rn->HIDData->StartMsg->Interface->IFC_ID;
		rn->GamepadNode.un_Data = &rn->Gamepad;

		NODE_ADDTAIL( &usbbase->usb_HID_Gamepads, &rn->GamepadNode );
	}

	state.Sequence++;

	MEM_COPY( &state, &rn->Gamepad, sizeof( state ) );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --
