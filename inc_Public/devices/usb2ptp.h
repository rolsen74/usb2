/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2PTP_H
#define DEVICES_USB2PTP_H

#include <exec/types.h>

// Send to PTP: with DoPkt. Arg1 points to the request and Arg2 is its size.
// The caller owns Path and Data until DoPkt returns. Res2 is a DOS error.
#define ACTION_USB2_PTP_CAMERA 0x55425054

enum USB2_PTPCameraOperation
{
	USB2_PTP_CAPTURE,
	USB2_PTP_THUMBNAIL,
	USB2_PTP_DESCRIBE_PROPERTY,
	USB2_PTP_GET_PROPERTY,
	USB2_PTP_SET_PROPERTY
};

struct USB2_PTPCameraRequest
{
	CONST_STRPTR Path;
	APTR Data;
	ULONG Length;
	ULONG Actual;
	ULONG Operation;
	volatile ULONG Cancelled; // Initialize to zero. Set to 1 to request cancellation.
	ULONG Code; // Capture format (zero for device default), or property code.
};

#endif
