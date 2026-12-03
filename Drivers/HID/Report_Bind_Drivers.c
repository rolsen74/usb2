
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

SEC_CODE S32 Report_Bind_Drivers( struct USBBase *usbbase, struct HIDData *hd )
{
struct HID_ReportNode *rn;
enum TaskReturn stat;
S32 error;
U32 started;
PTR init;
PTR main;
PTR free;
STR name;
S32 gamepad;

	gamepad = FALSE;
	error = TRUE;
	started = 0;

	// --

	rn = Header_Head( & hd->Reports );

	while( rn )
	{
		// --

		main = NULL;
		name = NULL;

		switch( rn->UsageID )
		{
			case 0x00010001: // Pointer
			case 0x00010002: // Mouse
			{
				name = "Mouse";
				init = HID_Pointer_Init;
				main = HID_Pointer_Main;
				free = HID_Pointer_Free;
				rn->Pointer_Data = __Mouse_Data;
				break;
			}

			case 0x00010004: // Joystick
			case 0x00010005: // Gamepad
			{
				name = "Gamepad";
				init = HID_Pointer_Init;
				main = HID_Pointer_Main;
				free = HID_Pointer_Free;
				rn->Pointer_Data = HID_Gamepad_Data;
				rn->Gamepad.Hat = -1;
				rn->GamepadHat = -1;
				rn->LegacyGamepad = ! gamepad;

				break;
			}

			case HID_USAGE_DIGITIZER:
			case HID_USAGE_PEN:
			{
				name = "Tablet";
				init = HID_Pointer_Init;
				main = HID_Pointer_Main;
				free = HID_Pointer_Free;
				rn->Pointer_Data = Tablet_Data;
				break;
			}

			case 0x00010006: // Keyboard
			case 0x00010007: // Keypad
			{
				name = "Keyboard";
				init = __Keyboard_Init;
				main = __Keyboard_Main;
				free = __Keyboard_Free;
				break;
			}

			case HID_USAGE_TOUCH_SCREEN:
			case HID_USAGE_TOUCH_PAD:
			{
				name = ( rn->UsageID == HID_USAGE_TOUCH_PAD ) ? "Touch Pad" : "Touch Screen";
				init = HID_Pointer_Init;
				main = HID_Pointer_Main;
				free = HID_Pointer_Free;
				rn->Pointer_Data = Touch_Data;
				break;
			}

			case 0x00010080: // System Control
			{
				break;
			}

			case 0x000c0001: // Consumer Control
			{
				name = "Media Keys";
				init = HID_Pointer_Init;
				main = HID_Pointer_Main;
				free = HID_Pointer_Free;
				rn->Pointer_Data = HID_Media_Data;
				break;
			}

			default:
			{
				break;
			}
		}

		// --

		rn->TaskName = name;

		if ( ( main ) && ( rn->BitHeader.uh_Head ) )
		{
			stat = TASK_START(
				TASK_Tag_Func_Init, init,
				TASK_Tag_Func_Main, main,
				TASK_Tag_Func_Free, free,
				TASK_Tag_UserData, rn,
				TASK_Tag_Prioity, hd->TaskAdr->tc_Node.ln_Pri,
				TASK_Tag_ASync, &hd->ASync_Drivers,
				TASK_Tag_Type, TASK_Type_HID,
				TASK_Tag_Name, name,
				TAG_END
			);

			if ( ( stat == TASK_Return_Stack_Okay ) || ( stat == TASK_Return_Okay ) )
			{
				started++;
				gamepad |= rn->Pointer_Data == HID_Gamepad_Data;
			}
			else
			{
				rn->Running = FALSE;
				hd->AllocationFailed = TRUE;
			}
		}
		else
		{
			rn->Running = FALSE;
		}

		rn = Node_Next( rn );
	}

	error = ( started == 0 );

//bailout:

	return(	error );
}
