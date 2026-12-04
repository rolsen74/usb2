/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_CDC_ISDN_H
#define USB2_CDC_ISDN_H

#define CDC_ISDN_USB_TERMINAL 0x09
#define CDC_ISDN_NETWORK_TERMINAL 0x0a
#define CDC_ISDN_PROTOCOL_UNIT 0x0b
#define CDC_ISDN_EXTENSION_UNIT 0x0c
#define CDC_ISDN_MANAGEMENT 0x0d
#define CDC_ISDN_NONVOLATILE 0x01
#define CDC_ISDN_CLEAR 0x02
#define CDC_ISDN_SET 0x04
#define CDC_ISDN_SET_UNIT 0x37
#define CDC_ISDN_GET_UNIT 0x38
#define CDC_ISDN_CLEAR_UNIT 0x39
#define CDC_ISDN_DATA_IN 0x01
#define CDC_ISDN_DATA_OUT 0x02

struct CDCISDNTopology
{
	U8 Entities[256];
	U8 Members[256];
	U8 Directions[256];
	U8 WrapperDirections[256];
	U8 TerminalIn[256];
	U8 TerminalOut[256];
	U8 Capabilities;
};

S32 CDC_ISDNTopology( const U8 *config, U32 size, U8 control, struct CDCISDNTopology *topology );

#endif
