
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef INTERFACES_USB2NCM_H
#define INTERFACES_USB2NCM_H

#include <exec/types.h>

#define USB2_ETH_CMD_NCM_FEATURES 0x8014
#define USB2_NCM_FEATURES_VERSION 1

/* Submit as a RAW SANA-II write with the usual buffer-management hooks.
 * The device fills the IPv4 header checksum and appends the Ethernet FCS.
 */
#define USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM 0x8015

/* RAW SANA-II write for unfragmented IPv4 or IPv6 TCP/UDP without IP options
 * or extension headers. Supply the IPv4 header checksum. The device fills
 * the TCP or UDP checksum and appends the Ethernet FCS.
 */
#define USB2_ETH_CMD_NCM_TX_TRANSPORT_CHECKSUM 0x8016

#define USB2_NCM_WAKE_GET_SUPPORTED 0
#define USB2_NCM_WAKE_GET 1
#define USB2_NCM_WAKE_SET 2

#define USB2_NCM_WAKE_MEDIA_CONNECT 0
#define USB2_NCM_WAKE_MEDIA_DISCONNECT 1
#define USB2_NCM_WAKE_MAGIC_PACKET 2

/* Pass this structure through ios2_Data and its size through ios2_DataLength.
 * The request operates on device wake filters. USB wake signalling and host
 * suspend and resume are managed outside this interface.
 */
struct USB2NCMFeatures
{
	ULONG Version;
	ULONG Operation;
	ULONG WakeType;    /* USB2_NCM_WAKE_* type for GET or SET */
	ULONG WakeEnabled; /* Boolean returned by GET or provided for SET */
	ULONG WakeSupported; /* Mask of supported types returned by GET_SUPPORTED */
};

#endif
