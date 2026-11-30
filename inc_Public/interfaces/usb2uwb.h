
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INTERFACES_USB2UWB_H
#define INTERFACES_USB2UWB_H

#include <exec/interfaces.h>
#include <devices/usb2.h>

#define USB2_UWB_DRIVER "cls_UWB.Driver"
#define USB2_UWB_INTERFACE "uwb"
#define USB2_UWB_CLASS_SUBCLASS 0x01
#define USB2_UWB_CLASS_PROTOCOL 0x02

#define USB2_UWB_HAS_ADDRESS ( 1U << 0 )
#define USB2_UWB_HAS_IES ( 1U << 1 )

struct USB2_UWBInfo
{
	USB2_ID FunctionID;
	U16 VendorID;
	U16 ProductID;
	U16 InformationBytes;
	U8 InterfaceNumber;
	U8 Flags;
	U8 Address[6];
	U8 Reserved[2];
};

struct USB2UWBIFace
{
	struct InterfaceData Data;
	U32 APICALL (*Obtain)( struct USB2UWBIFace *Self );
	U32 APICALL (*Release)( struct USB2UWBIFace *Self );
	void APICALL (*Expunge)( struct USB2UWBIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2UWBIFace *Self );
	// Returns the number of attached controllers. Copies at most capacity entries.
	U32 APICALL (*GetControllers)( struct USB2UWBIFace *Self, struct USB2_UWBInfo *entries, U32 capacity );
};

#endif
