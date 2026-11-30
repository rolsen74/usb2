
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef _STACK_MASTER_H_
#define _STACK_MASTER_H_

#define MASTER_START_PENDING (-1)

#define MAIN_RETURN_UNSET	0
#define MAIN_RETURN_EXIT	1
#define MAIN_RETURN_PROMOTE 2

#define DEVICE_ALERT_CAPACITY 8

struct DeviceAlert
{
	char Device[DEVICE_ALERT_NAME_SIZE];
	char Driver[DEVICE_ALERT_NAME_SIZE];
	U16 VendorID;
	U16 ProductID;
	S32 Added;
};

struct DesktopAlerts
{
	struct Library *Base;
	struct ApplicationIFace *Interface;
	U32 ID;
};

struct intern
{
#ifdef DO_DEBUG
	U32 StructID;
#endif

	S32 Stopping;
	volatile S32 PromotionReleased;

	S32 LauncherStarted;
	S32 LauncherRunning;

	struct DeviceAlert Alerts[DEVICE_ALERT_CAPACITY];
	struct Task *AlertTask;
	U32 AlertHead;
	U32 AlertCount;
	S32 AlertRunning;

	// -- Command MsgPort for Extern Commands
	struct USB2_MsgPort Cmd_MsgPort;
	// -- Notify Replys
	struct USB2_MsgPort Notify_ReplyMsgPort;

	// -- (Sub) Tasks Shutdown -- TaskMsg's
	struct USB2_Header	Shutdown_TM_List;
	struct USB2_MsgPort Task_Shutdown_MsgPort;

	// -- Timer Tick
	struct USB2_MsgPort Tick_MsgPort;
	S32					Tick_TimerAdded;
	struct TimeRequest	Tick_TimeRequest;
};

// --

struct MasterStartMsg
{
	PTR usbbase;
	PTR Parent;
	volatile S32 Result;
	U32 Mask;
};

SEC_CODE void Master_Service_Device_Alerts( struct USBBase *usbbase, struct intern *in );
SEC_CODE S32 Master_Play_Device_Alert( struct ExecIFace *IExec, S32 added, const char *path );
SEC_CODE void Master_Show_Device_Alert( struct ExecIFace *IExec, struct DesktopAlerts *desktop,
	const struct DeviceAlert *alert );
SEC_CODE void Master_Close_Desktop_Alerts( struct ExecIFace *IExec, struct DesktopAlerts *desktop );

#endif

// --
