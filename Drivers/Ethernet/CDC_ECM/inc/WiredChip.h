
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef CDC_ECM_WIRED_CHIP_H
#define CDC_ECM_WIRED_CHIP_H

#include <interfaces/usb2mbim.h>
#include <interfaces/usb2ncm.h>

#define NCM_PRESENCE_TYPES 3U

struct NCMWakeCaps
{
	U16 Patterns;
	U16 PatternBytes;
	U16 PacketTypes;
	U8 TCPPorts;
	U8 UDPPorts;
};

struct NCMPresenceCaps
{
	U16 Entries;
	U16 Payload;
	U8 Local;
	U8 Identifiers;
};
#include <interfaces/usb2ecm.h>

#define NCM_MEDIUM_NOTIFICATION_SIZE 18U
#define EEM_PACKET_MAX ( 2U + 0x07ffU )
#define ECM_FILTER_ALL_MULTICAST 0x000e
#define ECM_FILTER_LIST_MULTICAST 0x001c
#define ECM_FILTER_PROMISCUOUS 0x000f
#define ECM_FILTER_RESTORE_TRIES 3

struct ECMStatistic
{
	U64 Total;
	U64 Software;
	U32 Previous;
	U8 Selector;
};

// --

struct MBIMIPConfig
{
	U8 IPv4Address[4];
	U8 IPv4Gateway[4];
	U8 IPv4DNS[2][4];
	U8 IPv6Address[16];
	U8 IPv6Gateway[16];
	U8 IPv6DNS[2][16];
	U32 IPv4Prefix;
	U32 IPv6Prefix;
	U16 MTU;
	U8 IPv6Automatic;
};

// --

struct MBIMFragmentState
{
	U32 Total;
	U32 Next;
	U32 Length;
	U32 Expected;
};

struct MBIMRecovery
{
	struct MBIMFragmentState Assembly;
	U64 Started;
	U64 LastFragment;
	U32 ID;
	U32 ReplyLength;
	U8 Step;
	U8 Error;
};

#define MBIM_INDICATION_CAPACITY 512U

// --

struct NCMRxOffloads
{
	PTR Owner;
	U32 MaximumCoalesced;
	U16 CoalesceSupported;
	U16 Coalesce;
	U16 RSSSupported;
	U16 RSS;
	U8 Queues;
	U8 Released;
	U8 RawReader;
	U8 Unknown;
};

// --

#define WIRED_CHIP_FIELDS \
	struct USB2_EPResource *unit_ECMNotify; \
	U8 unit_ECMLink; \
	U8 unit_ECMPending; \
	U8 unit_ECMMAC; \
	U8 unit_ECMPowerFilters; \
	U8 unit_ECMAllMulticast; \
	U8 unit_ECMFilterRestoreTries; \
	U8 unit_ECMRestoreMulticastList; \
	U16 unit_ECMMulticastFilters; \
	U32 unit_ECMStatistics; \
	struct ECMStatistic unit_ECMPacketStats[4]; \
	U8 unit_CDCSubclass; \
	U8 unit_NCMCapabilities; \
	U8 unit_NCMFormat32; \
	U8 unit_NCMExtended; \
	U8 unit_NCMTxFCS; \
	U8 unit_NCMTxChecksum; \
	U8 unit_NCMTxVLAN; \
	U8 unit_NCMTxLSO; \
	U8 unit_NCMRxChecksum; \
	struct NCMRxOffloads unit_NCMRx; \
	U8 unit_NCMWake; \
	U32 unit_CDCPowerState; \
	U32 unit_NCMResponseCount; \
	U8 unit_NCMExternal; \
	struct NCMWakeCaps unit_NCMWakeCaps; \
	struct NCMPresenceCaps unit_NCMPresence[NCM_PRESENCE_TYPES]; \
	U8 unit_NCMNotifyLength; \
	U8 unit_NCMNotification[NCM_MEDIUM_NOTIFICATION_SIZE]; \
	U8 unit_EEMDiscard; \
	U8 unit_EEMTransferContinues; \
	U16 unit_EEMPartial; \
	U8 unit_EEMPacket[EEM_PACKET_MAX]; \
	U16 unit_NCMSequence; \
	U16 unit_NCMNDP; \
	U16 unit_NCMFrame; \
	U16 unit_NCMTxAlignment; \
	U16 unit_NCMTxDivisor; \
	U16 unit_NCMTxRemainder; \
	U16 unit_NCMTxDatagrams; \
	U16 unit_NCMRxAlignment; \
	U32 unit_NCMLinkBPS; \
	U32 unit_NCMOutMax; \
	U32 unit_NCMTxLSOMax; \
	U32 unit_CDCReceiveSize; \
	U32 unit_CDCSendSize; \
	S32 unit_RNDISInitialized; \
	S32 unit_RNDISResetPending; \
	S32 unit_RNDISFilterPending; \
	S32 unit_RNDISFilterSwitch; \
	U64 unit_RNDISRetry; \
	U64 unit_RNDISFilterRetry; \
	U64 unit_RNDISDeadline; \
	U64 unit_RNDISMediaPoll; \
	U64 unit_RNDISResponsePoll; \
	U64 unit_RNDISNotifyRetry; \
	U32 unit_RNDISOperation; \
	U32 unit_RNDISAppliedFilter; \
	U32 unit_RNDISPendingFilter; \
	U32 unit_RNDISPhase; \
	U8 unit_RNDISShorts; \
	U8 unit_RNDISAborting; \
	U8 unit_RNDISNotices; \
	U8 unit_RNDISNotifyDisabled; \
	U8 unit_RNDISControl[1024]; \
	S32 unit_CDCNegotiating; \
	S32 unit_CDCDataActive; \
	U32 unit_RNDISRequest; \
	U64 unit_RNDISActivity; \
	struct USB2_Interface *unit_CDCData; \
	U8 *unit_MBIMReply; \
	struct MsgPort *unit_MBIMWatchPort; \
	struct TimeRequest *unit_MBIMWatch; \
	U32 unit_MBIMPendingResponses; \
	struct MBIMFragmentState unit_MBIMIndicationState; \
	U64 unit_MBIMIndicationTime; \
	U8 unit_MBIMIndication[MBIM_INDICATION_CAPACITY]; \
	U16 unit_MBIMControlSize; \
	U16 unit_MBIMMTU; \
	U16 unit_MBIMMaxMTU; \
	U16 unit_MBIMMaxSegment; \
	U16 unit_MBIMDSSRxLimit; \
	U16 unit_MBIMDSSTxLimit; \
	U16 unit_MBIMPreferredMTU; \
	U32 unit_MBIMTransaction; \
	U8 unit_MBIMCapabilities; \
	U8 unit_MBIMIPType; \
	U8 unit_MBIMControlAlternate; \
	U8 unit_MBIMOpened; \
	U8 unit_MBIMOpenSent; \
	struct List unit_MBIMStreams; \
	struct IOSana2Req *unit_MBIMStreamControl; \
	struct MBIMRecovery unit_MBIMStreamExchange; \
	U8 unit_MBIMActivationSent; \
	U8 unit_MBIMPublished; \
	U8 unit_MBIMConfigChanged; \
	U64 unit_MBIMRetryTime; \
	U64 unit_MBIMPublishRetryTime; \
	struct MBIMRecovery unit_MBIMRecovery; \
	struct MBIMIPConfig unit_MBIMIPConfig; \
	char unit_MBIMAPN[101];

#define WIRED_ADAPTER USB2ETH_ADAPTER_UNKNOWN
#define WIRED_NAME "CDC ECM"
#define WIRED_ANY_INTERFACE
#define WIRED_RX_REQUEST_COUNT 3
#define WIRED_TX_REQUEST_COUNT 3
#define WIRED_RX_BUFFER_SIZE ( unit->unit_CDCReceiveSize )
#define WIRED_TX_HEADER_SIZE 0
#define WIRED_TX_BUFFER_SIZE ( unit->unit_CDCSendSize )
#define WIRED_MAX_TX_FRAMES 8U
#define WIRED_TX_BATCH_ENABLED(unit) ( ( (unit)->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( (unit)->unit_NCMTxDatagrams > 1 ) )
#define WIRED_TX_BATCH NCM_SendBatch
#define WIRED_VALIDATE_TX NCM_ValidateTX
#define WIRED_TX_FRAME_SIZE NCM_TxFrameSize
#define WIRED_FRAME_TX_REQUEST NCM_FrameRequestTX
#define WIRED_TX_ZLP
// A full-size NTB does not need a USB transfer terminator.
#define WIRED_TX_ALLOW_ZLP(unit, length) ( ( length ) != ( unit )->unit_NCMOutMax )
#define WIRED_RESET_RX(unit) EEM_ResetRX( unit )
#define WIRED_RX_LOST(unit, io) EEM_RXLost( unit, io )
#define WIRED_PREPARE_USB ECM_Prepare
#define WIRED_FREE_USB ECM_Free
#define WIRED_LOCAL_TX ECM_LocalTX
#define WIRED_PREPARE_MULTICAST ECM_PrepareMulticast
#define WIRED_UPDATE_MULTICAST ECM_UpdateMulticast
#define WIRED_CAN_PROMISCUOUS(unit) ( CDC_HAS_PACKET_FILTER( unit ) || ( (unit)->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) )
#define WIRED_ENABLE_PROMISCUOUS ECM_EnablePromiscuous
#define WIRED_REFRESH_FILTER ECM_RefreshFilter
#define WIRED_SHUTDOWN_FILTER ECM_ShutdownFilter
// Bulk IN can still contain frames captured before the driver's filter SET completed.
#define WIRED_FILTER_FOREIGN_UNICAST(unit) WIRED_CAN_PROMISCUOUS( unit )
#define WIRED_START_STATS ECM_StartStats
#define WIRED_STOP_STATS ECM_StopStats
#define WIRED_SAMPLE_STATS ECM_SampleStats
#define WIRED_UNIT_REGISTERED MBIM_Publish
#define WIRED_PREPARE_ONLINE CDC_PrepareOnline
#define WIRED_PREPARE_RECONFIGURE CDC_ResumePower
#define WIRED_FIXED_ADDRESS(unit) ( (unit)->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
#define WIRED_POWER_PAUSED CDC_PowerPaused
#define WIRED_LINK_UNCONFIGURED( u ) ( (u)->unit_NCMExternal || \
	( ( (u)->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) && RNDIS_FilterNeedsService( u ) ) )
#define WIRED_UNIT_UNREGISTERING MBIM_Unpublish
#define WIRED_ABORT_EXTRA_READ(unit, request) MBIM_AbortStreamRead( unit, request )
#define WIRED_FLUSH_EXTRA_READS(unit, owner, wire) MBIM_FlushStreamReads( unit, owner, wire )
#define WIRED_CLASS_COMPLETE(unit, request) MBIM_StreamComplete( unit, request )
#define WIRED_CLASS_COMMAND(unit, request) CDC_ClassCommand( unit, request )
#define WIRED_CLASS_COMMANDS USB2_ETH_CMD_MBIM_STREAM, USB2_ETH_CMD_ECM_CONTROL, USB2_ETH_CMD_NCM_FEATURES, USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM, USB2_ETH_CMD_NCM_TX_TRANSPORT_CHECKSUM, USB2_ETH_CMD_NCM_TX_SEGMENT, USB2_ETH_CMD_NCM_RX_OFFLOADS, USB2_ETH_CMD_NCM_RX_FRAME, USB2_ETH_CMD_NCM_PRESENCE, USB2_ETH_CMD_NCM_POWER, USB2_ETH_CMD_NCM_TX_CAPABILITIES, USB2_ETH_CMD_NCM_EXTERNAL, USB2_ETH_CMD_NCM_WAKE_CONTROL,
#define WIRED_ALLOW_ORDINARY_RX(unit) ( ( ! (unit)->unit_NCMRx.Coalesce ) && ( ! (unit)->unit_NCMRx.Unknown ) )
#define WIRED_ALLOW_RX_IO(unit) ( ! (unit)->unit_NCMRx.Unknown )
#define WIRED_SET_RX_OWNER NCM_SetRXOwner
#define WIRED_RELEASE_RX_OWNER NCM_ReleaseRXOwner
#define WIRED_SERVICE_RX_OWNER NCM_ServiceRXOwner
#define WIRED_ACCOUNT_TX(entry) ( (entry)->Request->ios2_Req.io_Command != USB2_ETH_CMD_MBIM_STREAM )
#define WIRED_LINK_NOTIFY_SIGNAL(unit) ( ( (unit)->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) ? RNDIS_Signals( unit ) : \
	( ( ( (unit)->unit_NCMExternal || (unit)->unit_MBIMRecovery.Step || (unit)->unit_MBIMStreamControl ) && \
	  (unit)->unit_ECMNotify ) ? (unit)->unit_ECMNotify->MsgPortBit : 0 ) )
#define WIRED_PAYLOAD_MTU(unit) ( ( unit )->unit_CDCSubclass == CDC_SUBCLASS_MBIM ? \
	( unit )->unit_MBIMMTU : ETHERNET_PAYLOAD_MTU )

#define WIRED_LINK_BPS(unit) ( ( ( unit )->unit_ECMLink ) && ( ( unit )->unit_NCMLinkBPS ) ? \
	( unit )->unit_NCMLinkBPS : WIRED_DEFAULT_BPS( unit ) )

#define CDC_SUBCLASS_ECM 0x06
#define CDC_SUBCLASS_EEM 0x0c
#define CDC_SUBCLASS_NCM 0x0d
#define CDC_SUBCLASS_MBIM 0x0e
#define CDC_SUBCLASS_RNDIS 0xff
#define CDC_ETHERNET( u ) ( ( (u)->unit_CDCSubclass == CDC_SUBCLASS_ECM ) || ( (u)->unit_CDCSubclass == CDC_SUBCLASS_NCM ) )
#define CDC_HAS_PACKET_FILTER( u ) ( ( (u)->unit_CDCSubclass == CDC_SUBCLASS_ECM ) || \
	( ( (u)->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( (u)->unit_NCMCapabilities & 1 ) ) )
#define RNDIS_HEADER 44
#define RNDIS_RECEIVE_MAX 16384
#define NCM_RECEIVE_MAX 16384U
#define NCM_SEND_MAX 16384U
#define NCM_NTH16_SIZE 12U
#define NCM_NTH32_SIZE 16U
#define NCM_NDP16_HEADER 8U
#define NCM_NDP32_HEADER 16U
#define NCM_NDP16_SIZE 16U
#define NCM_NDP32_SIZE 32U
#define NCM_NTHX_SIZE 16U
#define NCM_NDPX_SIZE 44U
#define NCM_ETH_HEADER 14U
#define NCM_VLAN_SIZE 4U
#define NCM_MAX_ETH_HEADER 22U
#define NCM_ETHERTYPE_IPV4 0x0800
#define NCM_ETHERTYPE_IPV6 0x86dd
#define NCM_ETHERTYPE_VLAN 0x8100
#define NCM_ETHERTYPE_SERVICE_VLAN 0x88a8
#define NCM_IPPROTO_TCP 6
#define NCM_IPPROTO_UDP 17
#define NCM_TX_TRANSPORT_COMMAND(cmd) ( ( (cmd) == USB2_ETH_CMD_NCM_TX_TRANSPORT_CHECKSUM ) || \
	( (cmd) == USB2_ETH_CMD_NCM_TX_SEGMENT ) )
#define NCM_TX_CHECKSUM_COMMAND(cmd) ( ( (cmd) == USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM ) || \
	( NCM_TX_TRANSPORT_COMMAND( cmd ) ) )
#define NCM_HAS_EXTENDED 0x80
#define NCM_TX_LSO_MASK ( USB2_NCM_SEGMENT_TCP4 | USB2_NCM_SEGMENT_TCP6 | \
	USB2_NCM_SEGMENT_UDP4 | USB2_NCM_SEGMENT_UDP6 )
#define NCM_TX_CAP_IP4_BASIC 0x01
#define NCM_TX_CAP_IP4_OPTIONS 0x02
#define NCM_TX_CAP_TCP 0x04
#define NCM_TX_CAP_UDP 0x08
#define NCM_TX_CAP_IP4 ( NCM_TX_CAP_IP4_BASIC | NCM_TX_CAP_IP4_OPTIONS )
#define NCM_TX_CAP_TRANSPORT ( NCM_TX_CAP_TCP | NCM_TX_CAP_UDP )
#define NCM_GET_EXTENDED_CAPABILITIES 0x8d
#define NCM_GET_EXTENDED_FEATURE 0x8e
#define NCM_SET_EXTENDED_FEATURE 0x8f
#define NCM_RX_OFFLOAD_SELECTOR 0x0500
#define NCM_RX_OFFLOAD_CHECKSUM 0x0000
#define NCM_RX_OFFLOAD_COALESCE 0x0100
#define NCM_RX_OFFLOAD_VLAN 0x0200
#define NCM_RX_OFFLOAD_RSS 0x0300
#define NCM_RX_COALESCE_MASK 0x000f
#define NCM_RX_RSS_MASK 0x01ff

struct devUnit;
struct WiredPacketStats;
struct IOSana2Req;
struct BufferManagement;

S32 CDC_ClassCommand( struct devUnit *unit, struct IOSana2Req *request );
S32 MBIM_AbortStreamRead( struct devUnit *unit, struct IOSana2Req *request );
void MBIM_FlushStreamReads( struct devUnit *unit, struct BufferManagement *owner, U32 wire );
void MBIM_StreamComplete( struct devUnit *unit, struct IOSana2Req *request );
struct IOSana2Req;

S32 ECM_Prepare( struct devUnit *unit, U32 *number );
void ECM_Free( struct devUnit *unit );
S32 ECM_PrepareMulticast( struct devUnit *unit );
void ECM_UpdateMulticast( struct devUnit *unit );
S32 ECM_SetPacketFilter( struct devUnit *unit, U16 filter );
S32 ECM_EnablePromiscuous( struct devUnit *unit );
void ECM_RefreshFilter( struct devUnit *unit );
void ECM_ShutdownFilter( struct devUnit *unit );
S32 ECM_ReadStatistic( struct devUnit *unit, U16 selector, U32 *value );
void ECM_StartStats( struct devUnit *unit, S32 reset );
void ECM_StopStats( struct devUnit *unit );
void ECM_SampleStats( struct devUnit *unit, struct WiredPacketStats *stats );
S32 ECM_ClassCommand( struct devUnit *unit, struct IOSana2Req *request );
S32 RNDIS_ResponseAvailable( const U8 *data, U32 length );
S32 RNDIS_Setup( struct devUnit *unit );
S32 RNDIS_EnablePromiscuous( struct devUnit *unit );
S32 RNDIS_FilterNeedsService( struct devUnit *unit );
S32 RNDIS_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 RNDIS_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
void RNDIS_CancelControl( struct devUnit *unit );
void RNDIS_Activity( struct devUnit *unit );
void RNDIS_Halt( struct devUnit *unit );
S32 RNDIS_NotificationReady( struct devUnit *unit, S32 failed );
U32 RNDIS_Signals( struct devUnit *unit );
void RNDIS_Service( struct devUnit *unit, S32 notified );
S32 Wired_LocalMAC( struct devUnit *unit );
S32 EEM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
void EEM_ResetRX( struct devUnit *unit );
void EEM_RXLost( struct devUnit *unit, const struct USB2_IORequest *io );
U32 EEM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
U32 CDC_EthernetCRC( const U8 *buffer, U32 length );
S32 NCM_Configure( struct devUnit *unit, S32 extended );
S32 NCM_RestoreLegacy( struct devUnit *unit );
void NCM_ConfigureFeatures( struct devUnit *unit );
void NCM_ConfigureMedium( struct devUnit *unit, U8 type );
S32 NCM_ClassCommand( struct devUnit *unit, struct IOSana2Req *request );
S32 NCM_ConfigureRxOffload( struct devUnit *unit, struct IOSana2Req *request );
S32 NCM_SetRxOffload( struct devUnit *unit, U16 feature, U16 mask, const U8 *key );
S32 NCM_IsRXOwner( const struct devUnit *unit, const struct IOSana2Req *request );
void NCM_SetRXOwner( struct devUnit *unit, PTR owner );
void NCM_QueueRxFrame( struct devUnit *unit, struct IOSana2Req *request );
void NCM_ReleaseRXOwner( struct devUnit *unit, PTR owner );
void NCM_ServiceRXOwner( struct devUnit *unit );
S32 NCM_ValidateCoalescing( const struct devUnit *unit, struct USB2NCMRxFrame *meta, const U8 *ndp, const U8 *packet, U32 length );
void NCM_DeliverRxFrame( struct devUnit *unit, struct USB2NCMRxFrame *metadata, const U8 *packet, U32 length, const U8 *tag );
S32 NCM_PresenceCommand( struct devUnit *unit, struct IOSana2Req *request );
S32 NCM_WakeControl( struct devUnit *unit, struct IOSana2Req *request );
S32 NCM_ExternalDescriptors( const U8 *config, U32 size, U8 interface, U8 *output, U32 capacity, U32 *actual );
S32 NCM_ExternalCommand( struct devUnit *unit, struct IOSana2Req *request );
S32 CDC_PowerCommand( struct devUnit *unit, struct IOSana2Req *request );
S32 CDC_PowerPaused( struct devUnit *unit );
S32 CDC_ResumePower( struct devUnit *unit );
S32 CDC_PrepareOnline( struct devUnit *unit );
S32 NCM_ReadPresenceCaps( struct NCMPresenceCaps *caps, const U8 *descriptor, U32 size );
S32 NCM_QueryTxCapabilities( const struct devUnit *unit, struct IOSana2Req *request );
U32 NCM_MaxSegmentedFrame( const struct devUnit *unit, U32 capacity, S32 insert_vlan );
void NCM_QueueOffload( struct devUnit *unit, struct IOSana2Req *request );
U32 NCM_TxFrameSize( const struct devUnit *unit, const struct IOSana2Req *request, U32 capacity );
S32 NCM_ValidateTX( struct devUnit *unit, struct IOSana2Req *request, U8 *frame, U32 length );
U32 NCM_FrameRequestTX( struct devUnit *unit, struct IOSana2Req *request, U8 *buffer, U32 length );
void NCM_UpdateMedium( struct devUnit *unit, const U8 *medium );
S32 NCM_ReserveRX( U32 *used, U32 offset, U32 length );
S32 NCM_DecodeExtendedRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 NCM_FrameExtendedTX( struct devUnit *unit, U8 *buffer, U32 length, U16 command, U16 mss );
U32 NCM_WriteExtendedDatagram( struct devUnit *unit, U8 *ndp, U8 *frame, U32 length, U16 command, U16 mss );
S32 NCM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
struct IONode;
S32 NCM_SendBatch( struct devUnit *unit, struct IONode *node );
U32 NCM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
U32 NCM_TxEthernetHeader( const U8 *frame, U32 length );
S32 NCM_InsertTxVLAN( const struct devUnit *unit, const U8 *frame, U16 command );
U32 NCM_FrameOffset( U32 divisor, U32 remainder, U32 start, U32 header );
U32 NCM_WorstFrameOffset( U32 divisor, U32 remainder, U32 start, U32 max_header );
U32 NCM_FrameDatagram( struct devUnit *unit, U8 *buffer, U32 frame, U32 length, const U8 *signature );
S32 MBIM_Prepare( struct devUnit *unit );
S32 MBIM_Setup( struct devUnit *unit );
S32 MBIM_Reconnect( struct devUnit *unit );
void MBIM_UpdateLink( struct devUnit *unit );
void MBIM_Close( struct devUnit *unit );
void MBIM_Status( struct devUnit *unit );
void MBIM_DrainPending( struct devUnit *unit );
void CDC_StopNotify( struct devUnit *unit );
void MBIM_Publish( struct devUnit *unit );
void MBIM_Unpublish( struct devUnit *unit );
void MBIM_Receive( struct devUnit *unit, const U8 *data, U32 length );
S32 ECM_LocalTX( struct devUnit *unit, struct IOSana2Req *request, U8 *frame, U32 length );

static inline U16
NCM_GetNetwork16( const U8 *data )
{
	return ( ( (U16) data[0] << 8 ) | data[1] );
}

// --

static inline U16
CDC_Get16( const U8 *data )
{
	return ( (U16) data[0] | ( (U16) data[1] << 8 ) );
}

static inline U32
CDC_Get32( const U8 *data )
{
	return ( (U32) CDC_Get16( data ) | ( (U32) CDC_Get16( data + 2 ) << 16 ) );
}

static inline void
CDC_Put16( U8 *data, U16 value )
{
	data[0] = value;
	data[1] = value >> 8;
}

static inline void
CDC_Put32( U8 *data, U32 value )
{
	CDC_Put16( data, value );
	CDC_Put16( data + 2, value >> 16 );
}

#endif
