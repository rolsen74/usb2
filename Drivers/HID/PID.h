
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
	struct USB2_PIDTransfer *Transfer;
	U32 Size;
	U32 Result;
};

#endif
