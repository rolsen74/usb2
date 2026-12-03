
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INTERFACES_USB2MBIM_H
#define INTERFACES_USB2MBIM_H

#include <exec/types.h>

#define USB2_ETH_CMD_MBIM_STREAM 0x8012
#define USB2_MBIM_STREAM_VERSION 1
#define USB2_MBIM_APN_SIZE 101
#define USB2_MBIM_STATUS_UNAVAILABLE 0xffffffffUL

enum USB2MBIMStreamKind
{
	USB2_MBIM_IP = 1,
	USB2_MBIM_DSS,
};

enum USB2MBIMStreamOperation
{
	USB2_MBIM_STREAM_OPEN = 1,
	USB2_MBIM_STREAM_CLOSE,
	USB2_MBIM_STREAM_IP_CONFIG,
	USB2_MBIM_STREAM_READ,
	USB2_MBIM_STREAM_WRITE,
};

enum USB2MBIMStreamIPType
{
	USB2_MBIM_STREAM_IPV4 = 1,
	USB2_MBIM_STREAM_IPV6,
	USB2_MBIM_STREAM_IPV4V6,
};

/* Pass this structure in IOSana2Req.ios2_Data with its size in ios2_DataLength.
 * Keep the structure and buffer valid until the request is replied.
 * IP_CONFIG returns the MBIM_IP_CONFIGURATION_INFO payload in USB byte order.
 * Actual is the number of bytes processed, or the required read buffer size
 * on S2ERR_MTU_EXCEEDED. IP streams report MTU zero until a session MTU
 * is known. Each IP version needs its own reported MTU before data I/O.
 */
struct USB2MBIMStreamIO
{
	ULONG Version;
	ULONG Operation;
	ULONG Kind;
	ULONG Session;
	APTR Buffer;
	ULONG Length;
	ULONG Actual;
	ULONG Status; /* MBIM status for a completed control exchange. */
	ULONG MTU;
	ULONG IPType;
	char APN[USB2_MBIM_APN_SIZE];
	UBYTE Service[16];
};

#endif
