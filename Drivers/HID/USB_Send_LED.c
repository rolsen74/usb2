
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

SEC_CODE static S32
SendReport( struct USBBase *usbbase, struct HID_ReportNode *rn, U8 id, U8 *report, U16 length )
{
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *sd;
	struct HIDData *hd;
	struct MsgPort *reply;

	S32 error;

	hd = rn->HIDData;

	SEMAPHORE_OBTAIN( &hd->Semaphore );

	sd = NULL;

	if ( hd->Res_Output )
	{
		ioreq = hd->Res_Output->IORequests[0];
	}
	else
	{
		sd = hd->Res_Control->SetupData;
		sd->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
		sd->RequestCode = REQCODE_Set_Report;
		sd->Value = LE_SWAP16( ( USBHID_REPORTTYPE_OUTPUT << 8 ) | id );
		sd->Index = LE_SWAP16( hd->StartMsg->InterfaceDescriptor->InterfaceNumber );
		sd->Length = LE_SWAP16( length );
		ioreq = hd->Res_Control->IORequests[0];
	}

	reply = ioreq->io_Message.mn_ReplyPort;
	// Synchronous control requests must signal the keyboard worker.
	ioreq->io_Message.mn_ReplyPort = &rn->Input_MsgPort.ump_MsgPort;
	ioreq->io_Command = CMD_WRITE;
	ioreq->io_Data = report;
	ioreq->io_Length = length;
	ioreq->io_SetupData = sd;
	ioreq->io_SetupLength = sd ? sizeof( *sd ) : 0;
	ioreq->io_TimeOut = 1000000;

	IO_DO( ioreq );

	if ( ( ioreq->io_Error ) && ( ioreq->io_Error != USB2Err_Device_Detached ) )
	{
		if ( ( ioreq->io_Error != USB2Err_Host_Stall ) || ( ! hd->Res_Output ) ||
			( ENDPOINTRES_DESTALL( hd->Res_Output ) ) )
		{
			IO_DO( ioreq );
		}
	}

	error = ioreq->io_Error || ( ioreq->io_Actual != length );
	ioreq->io_Message.mn_ReplyPort = reply;
	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;

	if ( ioreq->io_Error )
	{
		USBDEBUG( "HID: Set LED report %lu failed (%ld)", (U32) id, (S32) ioreq->io_Error );
	}

	SEMAPHORE_RELEASE( &hd->Semaphore );

	return ( ! error );
}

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

		TrackLEDs( usbbase, rn, ! SendReport( usbbase, rn, 0, &boot, sizeof( boot ) ) );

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
			failed |= ! SendReport( usbbase, rn, id, report, length );

			MEM_FREEVEC( report );
		}
	}

	TrackLEDs( usbbase, rn, failed );
}

// --
