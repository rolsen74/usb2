/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2MCTP_H
#define DEVICES_USB2MCTP_H

#include <exec/ports.h>
#include <exec/types.h>

#define USB2_MCTP_PORT "USB2Legacy MCTP"
#define USB2_MCTP_VERSION 1
#define USB2_MCTP_MAX_MESSAGE 4096
#define USB2_MCTP_TAG_OWNER 8

enum USB2_MCTP_Command
{
	USB2MCTP_Claim = 1,
	USB2MCTP_Release,
	USB2MCTP_Send,
	USB2MCTP_Receive
};

enum USB2_MCTP_Result
{
	USB2MCTP_Okay = 0,
	USB2MCTP_Invalid = -1,
	USB2MCTP_NoRoute = -2,
	USB2MCTP_Busy = -3,
	USB2MCTP_Empty = -4,
	USB2MCTP_TransferFailed = -5
};

/*
** Use Forbid/FindPort/PutMsg/Permit to submit this message atomically.
** Set Msg.mn_Length, Msg.mn_ReplyPort and Version. Wait for ReplyMsg before
** reusing the message or reply port. Claim returns a Token; use it with the
** same reply port for later requests. Release when done. A claim expires
** after 30 seconds without a request.
**
** Set EID (peer), Tag (0-7 plus optional Tag Owner), Length and Data on
** Send. Receive returns those fields. Data starts with the message type
** and integrity flag byte. One conversation per USB link can await a reply.
** Reply to an inbound request with its EID and tag with Tag Owner cleared.
*/
struct USB2_MCTP_Message
{
	struct Message Msg;
	uint16 Version;
	uint16 Command;
	int32 Result;
	uint32 Token;
	uint16 Length;
	uint8 EID;
	uint8 Tag;
	uint8 Data[USB2_MCTP_MAX_MESSAGE];
};

#endif
