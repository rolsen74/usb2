/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_DESKTOP_ALERT_H
#define USB2_DESKTOP_ALERT_H

#include <exec/types.h>

#define USB2_DESKTOP_ALERT_CAPACITY 8
#define DEVICE_ALERT_NAME_SIZE 64

struct DeviceAlert
{
	char Device[DEVICE_ALERT_NAME_SIZE];
	char Driver[DEVICE_ALERT_NAME_SIZE];
	uint16 VendorID;
	uint16 ProductID;
	int32 Added;
};

#endif
