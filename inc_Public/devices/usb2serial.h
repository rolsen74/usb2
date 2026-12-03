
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
#define USB2SERIAL_CMD_SEND_ENCAPSULATED_COMMAND 0x8004
#define USB2SERIAL_CMD_GET_ENCAPSULATED_RESPONSE 0x8005
#define USB2SERIAL_CMD_GET_LINE_CODING    0x8006
#define USB2SERIAL_CMD_SET_CONTROL_LINE_STATE 0x8007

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

/* The encapsulated commands use an IOExtSer and a byte buffer in io_Data.
** io_Length is the command length or response capacity, 1 to 65535.
** The host controller may impose a lower limit. On success, io_Actual
** is the number of bytes transferred. Keep the buffer valid until the
** request completes, including after AbortIO. An aborted Get can still
** have written to the buffer and reports zero in io_Actual.
*/

#define USB2SERIAL_STOP_BITS_1   0
#define USB2SERIAL_STOP_BITS_1_5 1
#define USB2SERIAL_STOP_BITS_2   2

#define USB2SERIAL_PARITY_NONE  0
#define USB2SERIAL_PARITY_ODD   1
#define USB2SERIAL_PARITY_EVEN  2
#define USB2SERIAL_PARITY_MARK  3
#define USB2SERIAL_PARITY_SPACE 4

/* GET_LINE_CODING returns this native-endian structure in io_Data.
** Set io_Length to sizeof this structure. Reserved is returned as zero.
*/
struct USB2SerialLineCoding
{
	ULONG Baud;
	UBYTE StopBits;
	UBYTE Parity;
	UBYTE DataBits;
	UBYTE Reserved;
};

#define USB2SERIAL_CONTROL_DTR ( 1U << 0 )
#define USB2SERIAL_CONTROL_RTS ( 1U << 1 )

/* SET_CONTROL_LINE_STATE takes a native-endian UWORD in io_Data.
** Set io_Length to sizeof(UWORD). Supply the entire state. Cleared
** bits deassert their signals. Successful io_Actual is zero.
*/

#endif
