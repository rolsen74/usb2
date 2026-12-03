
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
HID_Gamepad_Register( struct USBBase *usbbase, struct HID_ReportNode *rn )
{
	struct HID_BitNode *bn;
	struct HID_UsageNode *un;
	struct USB2_GamepadCaps *caps;

	U32 usage;
	U32 index;
	U32 first;
	U32 last;
	S64 span;

	// Worker promotion can re-enter the main loop with the same report node.
	if ( rn->Gamepad.InterfaceID )
	{
		return;
	}

	caps = &rn->GamepadCaps;
	caps->InterfaceID = rn->HIDData->StartMsg->Interface->IFC_ID;
	caps->Usage = rn->UsageID;
	caps->Flags = rn->GamepadPID;

	for ( bn = Header_Head( &rn->BitHeader ); bn; bn = Node_Next( bn ) )
	{
		if ( bn->Flags & 4 )
		{
			continue;
		}

		if ( ! ( bn->Flags & 2 ) )
		{
			for ( un = Header_Head( &bn->UsageHeader ); un; un = Node_Next( un ) )
			{
				first = MAX( un->Min, 0x00090001 );
				last = MIN( un->Max, 0x00090020 );

				for ( usage = first; usage <= last; usage++ )
				{
					caps->ButtonMask |= 1U << ( usage - 0x00090001 );
				}
			}

			continue;
		}

		span = bn->MaxLogical - bn->MinLogical;

		for ( index = 0; index < bn->BitCount; index++ )
		{
			usage = Report_Get_Usage( bn, index, TRUE );

			if ( ( usage >= 0x00090001 ) && ( usage <= 0x00090020 ) )
			{
				caps->ButtonMask |= 1U << ( usage - 0x00090001 );
			}
			else if ( ( usage >= 0x00010030 ) && ( usage < 0x00010030 + USB2_GAMEPAD_AXES ) &&
				( span > 0 ) )
			{
				caps->AxisMask |= 1U << ( usage - 0x00010030 );
			}
			else if ( ( ( usage == 0x00010039 ) && ( ( span == 7 ) || ( span == 3 ) ) ) ||
				( ( usage >= 0x00010090 ) && ( usage <= 0x00010093 ) ) )
			{
				caps->Flags |= USB2_GAMEPAD_HAS_HAT;
			}
		}
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	rn->Gamepad.InterfaceID = caps->InterfaceID;
	rn->GamepadNode.un_Data = rn;

	NODE_ADDTAIL( &usbbase->usb_HID_Gamepads, &rn->GamepadNode );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --
