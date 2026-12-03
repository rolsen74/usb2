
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

SEC_CODE void
HID_PID_Publish( struct USBBase *usbbase, struct HIDData *hd )
{
	if ( hd->PID_Interface )
	{
		return;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	hd->PID_Interface = hd->StartMsg->Interface->IFC_ID;
	hd->PID_Node.un_Data = hd;

	NODE_ADDTAIL( &usbbase->usb_HID_PID, &hd->PID_Node );

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );
}

// --

SEC_CODE void
HID_PID_Unpublish( struct USBBase *usbbase, struct HIDData *hd )
{
	struct HID_PIDCommand *request;

	if ( ! hd->PID_Interface )
	{
		return;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	NODE_REMNODE( &usbbase->usb_HID_PID, &hd->PID_Node );

	hd->PID_Interface = 0;

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	while ( ( request = MSGPORT_GETMSG( &hd->PID_MsgPort ) ) )
	{
		request->Result = 0;

		MSGPORT_REPLYMSG( request );
	}
}

// --

SEC_CODE void
HID_PID_Process( struct USBBase *usbbase, struct HIDData *hd )
{
	struct HID_PIDCommand *request;

	if ( ( request = MSGPORT_GETMSG( &hd->PID_MsgPort ) ) )
	{
		if ( request->Allocate )
		{
			request->Result = HID_PID_Allocate( usbbase, hd, request->Allocate, request->Size );
		}
		else if ( request->Gain )
		{
			request->Result = HID_PID_Gain( usbbase, hd, request->Gain );
		}
		else
		{
			request->Result = HID_PID_Transfer( usbbase, hd, request );
		}

		MSGPORT_REPLYMSG( request );

		TASK_SIGNAL( hd->TaskAdr, hd->PID_MsgPort.ump_Signal.sig_Signal_Mask );
	}
}

// --

SEC_CODE static U32
Submit( struct USBBase *usbbase, USB2_ID id, struct HID_PIDCommand *request )
{
	struct MsgPort *reply;
	struct USB2_Node *node;
	struct HIDData *hd;
	struct ExecIFace *IExec;

	S32 queued;

	IExec = usbbase->usb_IExec;

	reply = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		return ( 0 );
	}

	request->Message.mn_ReplyPort = reply;
	request->Message.mn_Length = sizeof( *request );
	queued = FALSE;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_PID ); node; node = Node_Next( node ) )
	{
		hd = node->un_Data;

		if ( ( hd->PID_Interface == id ) && ( hd->TaskAdr != TASK_FIND () ) )
		{
			MSGPORT_PUTMSG( &hd->PID_MsgPort, request );

			queued = TRUE;
			break;
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	if ( queued )
	{
		IExec->WaitPort( reply );

		IExec->GetMsg( reply );
	}

	IExec->FreeSysObject( ASOT_PORT, reply );

	return ( request->Result );
}

// --

SEC_CODE U32
HID_PID_Submit( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size, U32 raw )
{
	struct HID_PIDCommand request;
	struct USB2_HIDReportTransfer transfer;

	if ( ( ! id ) || ( ! buffer ) || ( size <= sizeof( transfer ) ) ||
		( size > sizeof( transfer ) + HID_MAX_REPORT_BYTES ) )
	{
		return ( 0 );
	}

	MEM_COPY( buffer, &transfer, sizeof( transfer ) );

	if ( ( transfer.Reserved ) || ( transfer.Read > 1 ) ||
		( ( transfer.ReportType == USB2_HID_REPORT_INPUT ) && ( ( ! raw ) || ( ! transfer.Read ) ) ) ||
		( ( transfer.ReportType == USB2_HID_REPORT_OUTPUT ) && ( transfer.Read ) && ( ! raw ) ) )
	{
		return ( 0 );
	}

	MEM_SET( &request, 0, sizeof( request ) );

	request.Data = (U8 *) buffer + sizeof( transfer );
	request.ReportID = transfer.ReportID;
	request.ReportType = transfer.ReportType;
	request.Read = transfer.Read;
	request.Raw = raw;
	request.Size = size;

	return ( Submit( usbbase, id, &request ) );
}

// --

SEC_CODE U32
HID_PID_SubmitGain( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size )
{
	struct HID_PIDCommand request;
	struct USB2_PIDGain *gain;

	if ( ( ! id ) || ( ! buffer ) || ( size != sizeof( *gain ) ) )
	{
		return ( 0 );
	}

	gain = buffer;

	if ( ( gain->Write > USB2_PID_GAIN_WRITE_OUTPUT ) || ( gain->Reserved[0] ) || ( gain->Reserved[1] ) )
	{
		return ( 0 );
	}

	MEM_SET( &request, 0, sizeof( request ) );

	request.Gain = gain;

	return ( Submit( usbbase, id, &request ) );
}

// --


SEC_CODE U32
HID_PID_SubmitAllocate( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size )
{
	struct HID_PIDCommand request;

	if ( ( ! buffer ) || ( size < sizeof( struct USB2_PIDAllocate ) ) )
	{
		return ( 0 );
	}

	((struct USB2_PIDAllocate *) buffer)->Created = FALSE;

	if ( ( ! id ) || ( size == sizeof( struct USB2_PIDAllocate ) ) )
	{
		return ( 0 );
	}

	MEM_SET( &request, 0, sizeof( request ) );

	request.Allocate = buffer;
	request.Size = size;

	return ( Submit( usbbase, id, &request ) );
}

// --
