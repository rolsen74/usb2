
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef UWB_H
#define UWB_H

#include <proto/exec.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2uwb.h>

#define UWB_EXEC_RC_CMD 40
#define UWB_DEV_ADDR 17
#define UWB_GET_IE 18
#define UWB_EVENT_BUFFER_SIZE 4096U
#define UWB_TRANSFER_TIMEOUT 1000000U

struct UWBDriver
{
	struct Library Library;
	struct SignalSemaphore Lock;
	struct List Controllers;
};

struct UWBController
{
	struct Node Node;
	struct USB2_UWBInfo Info;
	struct USB2_Register *Registration;
	struct USB2_EPResource *Events;
	S32 Stopped;
};

U32 UWB_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
U32 UWB_GetControllers( struct USB2UWBIFace *Self, struct USB2_UWBInfo *entries, U32 capacity );
S32 UWB_Check_Stop( struct UWBController *controller, U32 signals );
void UWB_Read_Info( struct UWBController *controller );
S32 UWB_Exchange( struct UWBController *controller, U8 *command, U16 length );

#endif
