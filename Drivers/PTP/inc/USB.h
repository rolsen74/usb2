
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef INC_ALL_H
#error Include "inc/All.h" first
#endif

#ifndef INC_USB_H
#define INC_USB_H

// --

struct USB_Struct
{
	struct USB2_DriverMessage *		us_StartMsg;
	struct USB2_Register *			us_Register;
	struct USB2_EPResource *		us_Res_BulkIn;
	struct USB2_EPResource *		us_Res_BulkOut;
	struct USB2_EPResource *		us_Res_Events;
	struct USB2_IORequest *		us_EventIO;
	U32								us_EventErrors;
	struct MsgPort *				us_CmdMsgPort;
	struct CameraInfoNode			us_CameraNode;
	U32								us_TransactionID;
	U32								us_EventUsed;
	U8								us_EventData[PTP_USB_Event_MaxSize];
	S32								us_Session;
	S32								us_Published;
	S32								us_TransportFailed;
	S32								us_SplitHeader;
	S32 us_RefreshDeviceInfo;
	S32 us_SessionLost;
	S32 us_BulkError;
	S32 us_BulkSubmitted;
	U32 us_ActiveTransaction;
	struct CommandMessage *us_ActiveRequest;
	U8 us_BulkInAddress;
	U8 us_BulkOutAddress;
	U8 us_EventAddress;
	S32								us_Running;
	S32								us_Detached;
};

// --

#endif
