/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_MBIM_H
#define USB2_MBIM_H

#define MBIM_OPEN 1U
#define MBIM_CLOSE 2U
#define MBIM_COMMAND 3U
#define MBIM_DONE 0x80000000U
#define MBIM_FUNCTION_ERROR 0x80000004U
#define MBIM_INDICATE 0x80000007U

#define MBIM_CID_PACKET_SERVICE 10U
#define MBIM_CID_CONNECT 12U
#define MBIM_CID_IP_CONFIGURATION 15U
#define MBIM_ATTACHED 2U
#define MBIM_ACTIVATED 1U
#define MBIM_DEACTIVATED 3U
#define MBIM_IPV4 1U

#define MBIM_APN_VAR "USB2-MBIM-APN"
#define MBIM_APN_OLD_VAR "USB2MBIM_APN"
#define MBIM_CONNECT_INFO_MAX 260U
#define MBIM_IP_INFO_SIZE 60U
#define MBIM_CONTROL_MAX 4096U
#define MBIM_CONTROL_MIN 512U
#define MBIM_TIMEOUT 2000000U
#define MBIM_NETWORK_TIMEOUT 30000000U

U32 MBIM_Exchange( struct devUnit *unit, U32 type, U8 *request, U16 size, U32 timeout );
U32 MBIM_BasicCommand( struct devUnit *unit, U32 cid, S32 set, const U8 *data, U16 size, U32 timeout );
S32 MBIM_ActivateIPv4( struct devUnit *unit );
S32 MBIM_ReadIPv4( struct devUnit *unit );

#endif
