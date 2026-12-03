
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

SEC_CODE static void
TrackLEDs( struct USBBase *usbbase, struct HID_ReportNode *rn, S32 failed )
{
	rn->LED_Dirty = failed;

	if ( ! failed )
	{
		rn->LED_Tries = 0;
	}
	else if ( ( ! rn->LED_TimerAdded ) && ( rn->LED_Tries < 3 ) && ( rn->Running ) )
	{
		rn->LED_Tries++;
		rn->LED_TimerAdded = TRUE;
		rn->LED_Timer.Time.Seconds = 0;
		rn->LED_Timer.Time.Microseconds = 200000;
		rn->LED_Timer.Request.io_Command = TR_ADDREQUEST;

		IO_SEND( &rn->LED_Timer );
	}
}

// --

SEC_CODE void
USB_Send_LED( struct USBBase *usbbase, struct HID_ReportNode *rn, U32 leds )
{
	struct HID_ReportLayout *layout;
	struct HID_BitNode *bn;

	U8 *report;
	U8 boot;
	U32 id;
	U32 index;
	U32 offset;
	U32 usage;
	U32 length;
	S32 failed;

	failed = FALSE;

	if ( rn->LED_LastWanted != leds )
	{
		rn->LED_LastWanted = leds;
		rn->LED_Tries = 0;
	}

	if ( rn->HIDData->Driver_Mode == HID_DMode_Boot )
	{
		boot = leds;

		TrackLEDs( usbbase, rn, ! HID_Write_Output( usbbase, rn->HIDData, &rn->Input_MsgPort.ump_MsgPort, 0, &boot, sizeof( boot ) ) );

		return;
	}

	for ( id = 0; id < 256; id++ )
	{
		layout = rn->HIDData->Layouts[id];

		if ( ( ! layout ) || ( layout->Owner[HID_Report_Output] != rn ) )
		{
			continue;
		}

		length = ( layout->Bits[HID_Report_Output] + 7 ) / 8;
		report = NULL;

		for ( bn = Header_Head( &rn->OutputHeader ); bn; bn = Node_Next( bn ) )
		{
			if ( ( bn->ReportID != id ) || ( ! ( bn->Flags & 2 ) ) )
			{
				continue;
			}

			for ( index = 0; index < bn->BitCount; index++ )
			{
				usage = Report_Get_Usage( bn, index, TRUE );

				if ( ( usage < 0x00080001 ) || ( usage > 0x00080005 ) )
				{
					continue;
				}

				if ( ! report )
				{
					report = MEM_ALLOCVEC( length, TRUE );

					if ( ! report )
					{
						TrackLEDs( usbbase, rn, TRUE );

						return;
					}

					report[0] = id;
				}

				if ( leds & ( 1U << ( usage - 0x00080001 ) ) )
				{
					offset = bn->BitOffset + index * bn->BitSize;
					report[offset / 8] |= 1U << ( offset & 7 );
				}
			}
		}

		if ( report )
		{
			failed |= ! HID_Write_Output( usbbase, rn->HIDData, &rn->Input_MsgPort.ump_MsgPort, id, report, length );

			MEM_FREEVEC( report );
		}
	}

	TrackLEDs( usbbase, rn, failed );
}

// --
