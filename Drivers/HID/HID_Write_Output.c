
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"
#include "PID.h"

// --

SEC_CODE S32
HID_Write_Output( struct USBBase *usbbase, struct HIDData *hd, struct MsgPort *worker, U8 id, U8 *report, U16 length )
{
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *sd;
	struct MsgPort *reply;
	const struct HID_ReportLayout *layout;
	const struct HID_ReportLayout *other;

	S32 error;
	S32 stalled;
	U32 number;
	U32 packet;
	U32 add_zero;

	SEMAPHORE_OBTAIN( &hd->Semaphore );

	sd = NULL;
	packet = 0;
	add_zero = FALSE;

	if ( hd->Res_Output )
	{
		ioreq = hd->Res_Output->IORequests[0];
		layout = hd->Driver_Mode == HID_DMode_Report ? hd->Layouts[id] : NULL;
		packet = hd->Res_Output->EndPointMax;

		// HID shorter reports terminate with a short packet when needed.
		for ( number = 0; ( layout ) && ( packet ) && ( ! ( length % packet ) ) && ( number < 256 ); number++ )
		{
			other = hd->Layouts[number];

			if ( ( other ) && ( ! other->PIDSampleDefinition ) &&
				( other->Bits[HID_Report_Output] > (U32) length * 8 ) &&
				( ( length > packet ) || ( other->Owner[HID_Report_Output] == layout->Owner[HID_Report_Output] ) ) )
			{
				add_zero = TRUE;
				break;
			}
		}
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
	if ( worker )
	{
		ioreq->io_Message.mn_ReplyPort = worker;
	}

	ioreq->io_Command = CMD_WRITE;
	ioreq->io_Data = report;
	ioreq->io_Length = length;
	ioreq->io_SetupData = sd;
	ioreq->io_SetupLength = sd ? sizeof( *sd ) : 0;
	ioreq->io_TimeOut = 1000000;
	ioreq->io_AddZeroPackets = add_zero;

	IO_DO( ioreq );

	if ( ( worker ) && ( ioreq->io_Error ) && ( ioreq->io_Error != USB2Err_Device_Detached ) )
	{
		if ( ( ioreq->io_Error != USB2Err_Host_Stall ) || ( ! hd->Res_Output ) ||
			( ENDPOINTRES_DESTALL( hd->Res_Output ) ) )
		{
			if ( ! add_zero )
			{
				IO_DO( ioreq );
			}
		}
	}

	error = ioreq->io_Error || ( ioreq->io_Actual != length );
	stalled = ( ! sd ) && ( ioreq->io_Error == USB2Err_Host_Stall );
	ioreq->io_Message.mn_ReplyPort = reply;
	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;
	ioreq->io_AddZeroPackets = FALSE;

	if ( ioreq->io_Error )
	{
		USBDEBUG( "HID: Write output report %lu failed (%ld)", (U32) id, (S32) ioreq->io_Error );
	}

	if ( ( stalled ) && ( ! worker ) )
	{
		ENDPOINTRES_DESTALL( hd->Res_Output );

		// A later packet can stall after the device accepted report data.
		if ( ( ! add_zero ) && ( length <= packet ) )
		{
			error = ! HID_PID_Control( usbbase, hd, id, USBHID_REPORTTYPE_OUTPUT, FALSE, report, length );
		}
	}

	SEMAPHORE_RELEASE( &hd->Semaphore );

	return ( ! error );
}

// --
