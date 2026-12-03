
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef DRIVERS_HID_PID_H
#define DRIVERS_HID_PID_H

struct HID_PIDCommand
{
	struct Message Message;
	U8 *Data;
	U8 ReportID;
	U8 ReportType;
	U8 Read;
	U32 Raw;
	struct USB2_PIDGain *Gain;
	struct USB2_PIDAllocate *Allocate;
	U32 Size;
	U32 Result;
};

SEC_CODE U32 HID_PID_Allocate( struct USBBase *usbbase, struct HIDData *hd, struct USB2_PIDAllocate *allocate, U32 size );
SEC_CODE U32 HID_PID_Control( struct USBBase *usbbase, struct HIDData *hd, U8 id, U8 type, U8 read, U8 *data, U32 length );
SEC_CODE U32 HID_PID_Gain( struct USBBase *usbbase, struct HIDData *hd, struct USB2_PIDGain *gain );

#endif
