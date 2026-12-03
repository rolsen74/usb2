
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

SEC_CODE void __Mouse_Scroll( 
	struct USBBase *usbbase,
	struct HID_ReportNode *rn UNUSED,
	struct RealRequest *ioreq,
	struct HID_BitNode *bn,
	U32 idx,
	U32 usage )
{
S32 raw;
	S64 value;

	raw = Report_Read_Value( usbbase, ioreq, bn, idx, bn->MinLogical < 0 );

	value = ( bn->MinLogical < 0 ) ? (S64) raw : (S64) (U32) raw;

	Input_Mouse_Scroll( usbbase, rn, MIN( value, INT32_MAX ), usage == 0x000c0238 );
}

// --
