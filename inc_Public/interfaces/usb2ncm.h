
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

#define USB2_ETH_CMD_NCM_PRESENCE 0x801a
#define USB2_ETH_CMD_NCM_POWER 0x801b
#define USB2_NCM_POWER_VERSION 1
#define USB2_NCM_PRESENCE_VERSION 1

/* Pass in ios2_Data. Operations, flags and state use USB2_PortPower in
 * <devices/usb2.h>. Take the SANA-II unit offline before suspending it.
 */
struct USB2NCMPower
{
	ULONG Version;
	ULONG Operation;
	ULONG Flags;
	ULONG State;
	LONG Result;
};

enum USB2NCMPresenceOperation
{
	USB2_NCM_PRESENCE_CAPABILITIES,
	USB2_NCM_PRESENCE_GET,
	USB2_NCM_PRESENCE_SET,
	USB2_NCM_PRESENCE_CLEAR,
};

enum USB2NCMPresenceType
{
	USB2_NCM_PRESENCE_ARP,
	USB2_NCM_PRESENCE_NS,
	USB2_NCM_PRESENCE_MDNS,
};

/* Pass through IOSana2Req.ios2_Data and set ios2_DataLength to the struct size.
 * The buffer contains the NCM 1.1 presence feature payload in USB byte order.
 * ARP and NS Identifiers are per-MAC indices. The mDNS Identifier is zero.
 * Keep the structure and buffer valid until the request is replied.
 */
struct USB2NCMPresence
{
	ULONG Version;
	ULONG Operation;
	ULONG Type;
	ULONG Identifier;
	APTR Buffer;
	ULONG Length;
	ULONG Actual;
	ULONG MaximumEntries;
	ULONG MaximumLocalEntries;
	ULONG MaximumIdentifiers;
	ULONG MaximumPayload;
};

#define USB2_ETH_CMD_NCM_EXTERNAL 0x801d
#define USB2_NCM_EXTERNAL_VERSION 1

enum USB2NCMExternalOperation
{
	USB2_NCM_EXTERNAL_DESCRIPTORS,
	USB2_NCM_EXTERNAL_STATUS,
	USB2_NCM_EXTERNAL_SEND,
	USB2_NCM_EXTERNAL_RECEIVE,
};

/* Pass through ios2_Data. DESCRIPTORS returns the wire-order Command Set
 * and Detail descriptors. STATUS returns a wrapping Response Available
 * count. SEND and RECEIVE require an exclusive SANA-II open.
 */
struct USB2NCMExternal
{
	ULONG Version;
	ULONG Operation;
	APTR Buffer;
	ULONG Length;
	ULONG Actual;
	ULONG ResponseCount;
};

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

#define USB2_ETH_CMD_NCM_RX_OFFLOADS 0x8018
#define USB2_ETH_CMD_NCM_RX_FRAME 0x8019
#define USB2_NCM_RX_VERSION 1
#define USB2_NCM_RSS_KEY_SIZE 40
#define USB2_NCM_RSS_MAX_QUEUES 16

enum USB2NCMRxOperation
{
	USB2_NCM_RX_GET_CAPABILITIES,
	USB2_NCM_RX_GET_CONFIGURATION,
	USB2_NCM_RX_SET_COALESCING,
	USB2_NCM_RX_SET_RSS
};

#define USB2_NCM_COALESCE_TCP4 0x0001
#define USB2_NCM_COALESCE_TCP6 0x0002
#define USB2_NCM_COALESCE_UDP4 0x0004
#define USB2_NCM_COALESCE_UDP6 0x0008

/* Numeric values match the NDPX receive metadata. Bit (type - 1) selects a hash. */
enum USB2NCMRssType
{
	USB2_NCM_RSS_NONE,
	USB2_NCM_RSS_IP4,
	USB2_NCM_RSS_TCP4,
	USB2_NCM_RSS_IP6,
	USB2_NCM_RSS_IP6_EXTENSIONS,
	USB2_NCM_RSS_TCP6,
	USB2_NCM_RSS_TCP6_EXTENSIONS,
	USB2_NCM_RSS_UDP4,
	USB2_NCM_RSS_UDP6,
	USB2_NCM_RSS_UDP6_EXTENSIONS
};

/* Use ios2_Data and ios2_DataLength for the corresponding request structure.
 * SET requires an exclusive SANA2OPF_MINE open, S2_OFFLINE and no pending reads.
 * A zero mask disables the corresponding offload.
 * For RSS, populate the key and request 1-16 queues when RSSMask is nonzero.
 * A hash selects Hash modulo RSSQueues. Unhashed frames use queue zero.
 * GET_CAPABILITIES returns the two support masks and effective maximum size.
 * GET_CONFIGURATION returns active masks and the configured queue count.
 */
struct USB2NCMRxOffloads
{
	ULONG Version;
	ULONG Operation;
	ULONG CoalesceMask;
	ULONG MaximumCoalescedSize;
	ULONG RSSMask;
	ULONG RSSQueues;
	UBYTE RSSKey[USB2_NCM_RSS_KEY_SIZE];
};

/* Asynchronous SANA2OPF_MINE raw read into Buffer, including the Ethernet
 * header and VLAN tag if present. Keep the structure and Buffer valid
 * through completion. Length reports the required capacity on a short buffer.
 * The ordinary SANA-II read commands are unavailable during coalescing.
 * CoalesceType is zero for an individual frame. For a coalesced frame,
 * SegmentCount, DuplicateAcks (TCP) or UDPSegmentSize (UDP) describe the
 * aggregate handed directly to the consumer for protocol processing.
 * TCP aggregates can have CountsValid zero. UDP aggregates lacking
 * segment boundary metadata are discarded.
 */
struct USB2NCMRxFrame
{
	ULONG Version;
	APTR Buffer;
	ULONG Capacity;
	ULONG Queue;
	ULONG Length;
	ULONG RSSType;
	ULONG RSSHash;
	ULONG CoalesceType;
	ULONG SegmentCount;
	ULONG DuplicateAcks;
	ULONG UDPSegmentSize;
	ULONG CountsValid;
};

/* RAW SANA-II write of a complete pre-segmentation Ethernet/IP/TCP or UDP
 * datagram. Set ios2_PacketType to the maximum transport payload in bytes
 * per segment (MSS). Supply the frame through ios2_Data and its byte count
 * through ios2_DataLength. Use the normal write copy hook. IP and UDP length
 * fields describe the complete input. The adapter supplies the checksums.
 */
#define USB2_ETH_CMD_NCM_TX_SEGMENT 0x8017

#define USB2_ETH_CMD_NCM_TX_CAPABILITIES 0x801c
#define USB2_NCM_TX_CAPABILITIES_VERSION 1
#define USB2_NCM_SEGMENT_TCP4 0x0001
#define USB2_NCM_SEGMENT_TCP6 0x0002
#define USB2_NCM_SEGMENT_UDP4 0x0004
#define USB2_NCM_SEGMENT_UDP6 0x0008

/* Pass through ios2_Data, set ios2_DataLength to the struct size and set
 * Version to USB2_NCM_TX_CAPABILITIES_VERSION. All size limits are byte
 * counts including Ethernet headers and VLAN tags, excluding the FCS.
 * The second input limit applies when the device inserts the supplied
 * outer 802.1Q tag. Zero means that this insertion is unavailable.
 * A zero SegmentationMask means that the unit offers no segmentation.
 */
struct USB2NCMTxCapabilities
{
	ULONG Version;
	ULONG SegmentationMask;
	ULONG MaximumFrameSize;
	ULONG MaximumFrameSizeWithVLANInsertion;
	ULONG MaximumSegmentSize;
};

#define USB2_NCM_WAKE_GET_SUPPORTED 0
#define USB2_NCM_WAKE_GET 1
#define USB2_NCM_WAKE_SET 2

#define USB2_NCM_WAKE_MEDIA_CONNECT 0
#define USB2_NCM_WAKE_MEDIA_DISCONNECT 1
#define USB2_NCM_WAKE_MAGIC_PACKET 2

#define USB2_ETH_CMD_NCM_WAKE_CONTROL 0x801e
#define USB2_NCM_WAKE_CONTROL_VERSION 1
#define USB2_NCM_WAKE_PATTERN 3
#define USB2_NCM_WAKE_ANY_PACKET 4
#define USB2_NCM_WAKE_TCP_UDP_PORT 5
#define USB2_NCM_WAKE_MDNS_RESPONDER 6
#define USB2_NCM_WAKE_REASON 255

/* Set ios2_Data to this structure, ios2_DataLength to its size, and Version
 * to USB2_NCM_WAKE_CONTROL_VERSION. Buffer holds the NCM 1.1 wire payload.
 * For a numbered
 * pattern use Filter and place the same number in the SET payload.
 * GET_SUPPORTED returns the mask and per-type limits. GET also supports
 * WAKE_REASON. Actual is the required length if the GET buffer is short.
 */
struct USB2NCMWakeControl
{
	ULONG Version;
	ULONG Operation;
	ULONG WakeType;
	ULONG Filter;
	APTR Buffer;
	ULONG Length;
	ULONG Actual;
	ULONG Supported;
	ULONG MaximumPatterns;
	ULONG MaximumPatternBytes;
	ULONG PacketTypes;
	ULONG MaximumTCPPorts;
	ULONG MaximumUDPPorts;
};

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
