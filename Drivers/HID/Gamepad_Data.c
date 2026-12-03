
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
	S32 raw;
	S64 value;
	S64 range;
	U32 mask;
	S64 hat;

	data = ioreq->req_Public.io_Data;
	id = rn->HIDData->NumberedInput ? data[0] : 0;

	MEM_COPY( &rn->Gamepad, &state, sizeof( state ) );

	for( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		if ( ( bn->ReportID != id ) || ( bn->Flags & 4 ) )
		{
			continue;
		}

		if ( ! ( bn->Flags & 2 ) )
		{
			bn->PointerButtons = 0;
		}

		range = bn->MaxLogical - bn->MinLogical;

		for( index = 0; index < bn->BitCount; index++ )
		{
			raw = Report_Read_Value( usbbase, ioreq, bn, index, bn->MinLogical < 0 );
			value = ( bn->MinLogical < 0 ) ? (S64) raw : (S64) (U32) raw;

			if ( ! ( bn->Flags & 2 ) )
			{
				if ( ( value >= bn->MinLogical ) && ( value <= bn->MaxLogical ) )
				{
					usage = Report_Get_Usage( bn, value - bn->MinLogical, FALSE );

					if ( ( usage >= 0x00090001 ) && ( usage <= 0x00090020 ) )
					{
						bn->PointerButtons |= 1U << ( usage - 0x00090001 );
					}
				}

				continue;
			}

			usage = Report_Get_Usage( bn, index, TRUE );

			if ( ( usage != 0x00010039 ) && ( bn->Flags & 0x40 ) &&
				( ( value < bn->MinLogical ) || ( value > bn->MaxLogical ) ) )
			{
				continue;
			}

			if ( ( usage >= 0x00090001 ) && ( usage <= 0x00090020 ) )
			{
				mask = 1U << ( usage - 0x00090001 );

				bn->PointerButtons = value ? ( bn->PointerButtons | mask ) : ( bn->PointerButtons & ~mask );
			}
			else if ( ( usage >= 0x00010030 ) && ( usage < 0x00010030 + USB2_GAMEPAD_AXES ) && ( range > 0 ) )
			{
				axis = usage - 0x00010030;
				value = MAX( bn->MinLogical, MIN( bn->MaxLogical, value ) ) - bn->MinLogical;
				state.AxisMask |= 1U << axis;
				state.Axes[axis] = (S32) ( ( (U64) value * 65535U ) / (U64) range ) - 32768;
			}
			else if ( usage == 0x00010039 )
			{
				hat = value - bn->MinLogical;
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

	state.Buttons = 0;

	for ( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		state.Buttons |= bn->PointerButtons;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	state.Sequence++;

	if ( ! state.Sequence )
	{
		state.Sequence = 1;
	}

	MEM_COPY( &state, &rn->Gamepad, sizeof( state ) );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --
