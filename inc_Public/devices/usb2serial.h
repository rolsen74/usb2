
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2SERIAL_H
#define DEVICES_USB2SERIAL_H

#include <exec/types.h>

#define USB2SERIAL_CMD_GET_COMM_FEATURE   0x8000
#define USB2SERIAL_CMD_SET_COMM_FEATURE   0x8001
#define USB2SERIAL_CMD_CLEAR_COMM_FEATURE 0x8002
#define USB2SERIAL_CMD_GET_ACM_STATUS     0x8003

#define USB2SERIAL_ABSTRACT_STATE  1
#define USB2SERIAL_COUNTRY_SETTING 2

#define USB2SERIAL_STATE_IDLE        ( 1U << 0 )
#define USB2SERIAL_STATE_MULTIPLEXED ( 1U << 1 )

/* Pass this in IOExtSer.IOSer.io_Data, with io_Length == sizeof this
** structure. Value is native-endian, and ignored for Get and Clear.
** Successful Get or Set reports the structure size; Clear reports zero.
*/
struct USB2SerialCommFeature
{
	UWORD Selector;
	UWORD Value;
};

#define USB2SERIAL_ACM_NETWORK_UNKNOWN 0
#define USB2SERIAL_ACM_NETWORK_DOWN    1
#define USB2SERIAL_ACM_NETWORK_UP      2

/* GET_ACM_STATUS uses an IOExtSer and returns this native-endian snapshot.
** ResponseNotifications counts Response Available notices since attach
** or reset. Reading this snapshot does not consume any modem response.
*/
struct USB2SerialACMStatus
{
	ULONG Network;
	ULONG ResponseNotifications;
};

#endif
