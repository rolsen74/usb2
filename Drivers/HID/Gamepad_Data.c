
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
	struct HID_UsageNode *un;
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
	U32 sample;
	U32 dpad;
	S32 x;
	S32 y;

	// HID D-pad usage order is up, down, right, left.
	static const S8 directions[3][3] =
	{
		{ 7, 0, 1 },
		{ 6, -1, 2 },
		{ 5, 4, 3 }
	};

	data = ioreq->req_Public.io_Data;
	id = rn->HIDData->NumberedInput ? data[0] : 0;
	sample = FALSE;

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

			for ( un = Header_Head( &bn->UsageHeader ); un; un = Node_Next( un ) )
			{
				sample |= ( un->Min <= 0x00090020 ) && ( un->Max >= 0x00090001 );
			}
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
						sample = TRUE;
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
				sample = TRUE;
			}
			else if ( ( usage >= 0x00010090 ) && ( usage <= 0x00010093 ) )
			{
				mask = 1U << ( usage - 0x00010090 );
				bn->GamepadDPad = value ? ( bn->GamepadDPad | mask ) : ( bn->GamepadDPad & ~mask );
				sample = TRUE;
			}
			else if ( ( usage >= 0x00010030 ) && ( usage < 0x00010030 + USB2_GAMEPAD_AXES ) && ( range > 0 ) )
			{
				axis = usage - 0x00010030;
				value = MAX( bn->MinLogical, MIN( bn->MaxLogical, value ) ) - bn->MinLogical;
				state.AxisMask |= 1U << axis;
				sample = TRUE;
				state.Axes[axis] = (S32) ( ( (U64) value * 65535U ) / (U64) range ) - 32768;
			}
			else if ( usage == 0x00010039 )
			{
				hat = value - bn->MinLogical;
				rn->GamepadHat = -1;
				sample = TRUE;

				if ( ( hat >= 0 ) && ( hat <= range ) )
				{
					if ( range == 7 )
					{
						rn->GamepadHat = hat;
					}
					else if ( range == 3 )
					{
						rn->GamepadHat = hat * 2;
					}
				}
			}
		}
	}

	if ( ! sample )
	{
		return;
	}

	state.Buttons = 0;
	dpad = 0;

	for ( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		state.Buttons |= bn->PointerButtons;
		dpad |= bn->GamepadDPad;
	}

	x = ( ( dpad & 4 ) != 0 ) - ( ( dpad & 8 ) != 0 );
	y = ( ( dpad & 2 ) != 0 ) - ( ( dpad & 1 ) != 0 );
	state.Hat = dpad ? directions[y + 1][x + 1] : rn->GamepadHat;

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
