
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef CDC_ECM_WIRED_CHIP_H
#define CDC_ECM_WIRED_CHIP_H

#define NCM_MEDIUM_NOTIFICATION_SIZE 18U
#define EEM_PACKET_MAX ( 2U + 0x07ffU )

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

#define WIRED_CHIP_FIELDS \
	struct USB2_EPResource *unit_ECMNotify; \
	U8 unit_ECMLink; \
	U8 unit_ECMPending; \
	U8 unit_ECMMAC; \
	U8 unit_CDCSubclass; \
	U8 unit_NCMCapabilities; \
	U8 unit_NCMFormat32; \
	U8 unit_NCMExtended; \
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
	U32 unit_CDCReceiveSize; \
	U32 unit_CDCSendSize; \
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
	U16 unit_MBIMPreferredMTU; \
	U32 unit_MBIMTransaction; \
	U8 unit_MBIMCapabilities; \
	U8 unit_MBIMIPType; \
	U8 unit_MBIMControlAlternate; \
	U8 unit_MBIMOpened; \
	U8 unit_MBIMOpenSent; \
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
#define WIRED_TX_ZLP
// A full-size NTB does not need a USB transfer terminator.
#define WIRED_TX_ALLOW_ZLP(unit, length) ( ( length ) != ( unit )->unit_NCMOutMax )
#define WIRED_RESET_RX(unit) EEM_ResetRX( unit )
#define WIRED_RX_LOST(unit, io) EEM_RXLost( unit, io )
#define WIRED_PREPARE_USB ECM_Prepare
#define WIRED_FREE_USB ECM_Free
#define WIRED_LOCAL_TX ECM_LocalTX
#define WIRED_UNIT_REGISTERED MBIM_Publish
#define WIRED_PREPARE_ONLINE MBIM_Reconnect
#define WIRED_UNIT_UNREGISTERING MBIM_Unpublish
#define WIRED_LINK_NOTIFY_SIGNAL(unit) ( ( unit )->unit_MBIMRecovery.Step && ( unit )->unit_ECMNotify ? \
	( unit )->unit_ECMNotify->MsgPortBit : 0 )
#define WIRED_PAYLOAD_MTU(unit) ( ( unit )->unit_CDCSubclass == CDC_SUBCLASS_MBIM ? \
	( unit )->unit_MBIMMTU : ETHERNET_PAYLOAD_MTU )

#define WIRED_LINK_BPS(unit) ( ( ( unit )->unit_ECMLink ) && ( ( unit )->unit_NCMLinkBPS ) ? \
	( unit )->unit_NCMLinkBPS : WIRED_DEFAULT_BPS( unit ) )

#define CDC_SUBCLASS_ECM 0x06
#define CDC_SUBCLASS_EEM 0x0c
#define CDC_SUBCLASS_NCM 0x0d
#define CDC_SUBCLASS_MBIM 0x0e
#define CDC_SUBCLASS_RNDIS 0xff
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
#define NCM_HAS_EXTENDED 0x80

struct devUnit;

S32 ECM_Prepare( struct devUnit *unit, U32 *number );
void ECM_Free( struct devUnit *unit );
S32 RNDIS_Setup( struct devUnit *unit );
S32 RNDIS_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 RNDIS_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
void RNDIS_Status( struct devUnit *unit );
void RNDIS_Activity( struct devUnit *unit );
void RNDIS_Keepalive( struct devUnit *unit );
S32 Wired_LocalMAC( struct devUnit *unit );
S32 EEM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
void EEM_ResetRX( struct devUnit *unit );
void EEM_RXLost( struct devUnit *unit, const struct USB2_IORequest *io );
U32 EEM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
U32 CDC_EthernetCRC( const U8 *buffer, U32 length );
S32 NCM_Configure( struct devUnit *unit, S32 extended );
S32 NCM_RestoreLegacy( struct devUnit *unit );
void NCM_ConfigureMedium( struct devUnit *unit );
void NCM_UpdateMedium( struct devUnit *unit, const U8 *medium );
S32 NCM_ReserveRX( U32 *used, U32 offset, U32 length );
S32 NCM_DecodeExtendedRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 NCM_FrameExtendedTX( struct devUnit *unit, U8 *buffer, U32 length );
S32 NCM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
struct IONode;
S32 NCM_SendBatch( struct devUnit *unit, struct IONode *node );
U32 NCM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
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
S32 ECM_LocalTX( struct devUnit *unit, struct IOSana2Req *request, const U8 *frame, U32 length );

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
