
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
__Keyboard_Main( struct USBBase *usbbase, PTR userdata, PTR in UNUSED )
{
	struct HID_ReportNode *rn;
	struct RealRequest *ioreq;
	struct Message *timer;
	struct USB2_WorkerHandoff handoff;

	U8 released[32];
	U32 wait;
	U32 mask;

	rn = userdata;
	wait = SIGBREAKF_CTRL_D | SIGBREAKF_CTRL_E | rn->IOReq_MsgPort.ump_Signal.sig_Signal_Mask |
		rn->Timer_MsgPort.ump_Signal.sig_Signal_Mask;

	MEM_SET( &handoff, 0, sizeof( handoff ) );

	handoff.Entry = __Keyboard_Main;
	handoff.Data = rn;
	handoff.Ports[0] = &rn->IOReq_MsgPort.ump_MsgPort;
	handoff.Ports[1] = &rn->Input_MsgPort.ump_MsgPort;
	handoff.Ports[2] = &rn->Timer_MsgPort.ump_MsgPort;
	handoff.Owners[0] = &rn->TaskAdr;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	if ( ! rn->KeyboardNode.un_Data )
	{
		rn->KeyboardNode.un_Data = rn;

		NODE_ADDTAIL( &usbbase->usb_HID_Keyboards, &rn->KeyboardNode );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	HID_Keyboard_LockLEDs( usbbase, rn );

	while ( TRUE )
	{
		while ( ( ioreq = MSGPORT_GETMSG( &rn->IOReq_MsgPort ) ) )
		{
			if ( rn->Running )
			{
				if ( rn->HIDData->Driver_Mode == HID_DMode_Boot )
				{
					if ( ioreq->req_Public.io_Actual >= sizeof( struct USB2_BootKeyboard ) )
					{
						__Boot_Keyboard_Data( usbbase, rn, ioreq );
					}
				}
				else
				{
					__Keyboard_Data( usbbase, rn, ioreq );
				}
			}

			MSGPORT_PUTMSG( &rn->HIDData->Return_MsgPort, ioreq );
		}

		if ( ! rn->Running )
		{
			break;
		}

		while ( ( timer = MSGPORT_GETMSG( &rn->Timer_MsgPort ) ) )
		{
			if ( timer == &rn->LED_Timer.Request.io_Message )
			{
				rn->LED_TimerAdded = FALSE;

				if ( ( rn->LED_Dirty ) && ( ! rn->LED_Timer.Request.io_Error ) )
				{
					USB_Send_LED( usbbase, rn, rn->Keyboard_LEDs );
				}
			}
			else
			{
				rn->Timer_Added = FALSE;

				if ( ! rn->Timer_IOReq.Request.io_Error )
				{
					__Keyboard_Timer( usbbase, rn );
				}
			}
		}

		mask = TASK_WAIT( wait );

		if ( mask & SIGBREAKF_CTRL_E )
		{
			handoff.Pending = mask;

			if ( USB2_PromoteWorker( usbbase, &handoff ) )
			{
				return;
			}
		}

		if ( ( mask & SIGBREAKF_CTRL_D ) && ( rn->Running ) )
		{
			HID_Keyboard_LockLEDs( usbbase, rn );
		}
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	NODE_REMNODE( &usbbase->usb_HID_Keyboards, &rn->KeyboardNode );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	MEM_SET( released, 0, sizeof( released ) );

	__Keyboard_Keys( usbbase, rn, released );

	HID_Media_Release( usbbase, rn );

	rn->TaskAdr = NULL;
}

// --
