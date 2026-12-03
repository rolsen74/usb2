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
#define MBIM_HOST_ERROR 4U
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
#define MBIM_IPV6 2U
#define MBIM_IPV4V6 3U
#define MBIM_IPV6_MIN_MTU 1280U

#define MBIM_APN_VAR "USB2-MBIM-APN"
#define MBIM_APN_OLD_VAR "USB2MBIM_APN"
#define MBIM_IP_TYPE_VAR "USB2-MBIM-IP-Type"
#define MBIM_CONNECT_HEADER 60U
#define MBIM_CONNECT_INFO_MAX 1284U
#define MBIM_IP_INFO_SIZE 60U
#define MBIM_CONTROL_MAX 4096U
#define MBIM_CONTROL_MIN 64U
#define MBIM_LOGICAL_BUFFER 65536U
#define MBIM_COMMAND_HEADER 48U
#define MBIM_INDICATE_HEADER 44U
#define MBIM_FRAGMENT_HEADER 20U
#define MBIM_FRAGMENT_TIMEOUT 1250000U
#define MBIM_ERROR_TIMEOUT_FRAGMENT 1
#define MBIM_ERROR_FRAGMENT_SEQUENCE 2
#define MBIM_ERROR_LENGTH 3
#define MBIM_ERROR_CANCEL 7
#define MBIM_TIMEOUT 2000000U
#define MBIM_NETWORK_TIMEOUT 30000000U

enum MBIMRecoveryStep
{
	MBIM_RECOVERY_IDLE,
	MBIM_RECOVERY_DEACTIVATE,
	MBIM_RECOVERY_CHECK_ATTACH,
	MBIM_RECOVERY_ATTACH,
	MBIM_RECOVERY_ACTIVATE,
	MBIM_RECOVERY_IP_CONFIG,
};

S32 MBIM_OpenTransport( struct devUnit *unit );
void MBIM_CloseTransport( struct devUnit *unit );
S32 MBIM_TimedIO( struct devUnit *unit, struct USB2_IORequest *io, U32 timeout );
S32 MBIM_Control( struct devUnit *unit, U8 *message, U16 length, S32 read, U32 timeout );
void MBIM_SendHostError( struct devUnit *unit, U32 transaction, U32 error );
U64 MBIM_Now( void );
U32 MBIM_Remaining( U64 start, U32 limit );
S32 MBIM_SendControl( struct devUnit *unit, U8 *message, U16 length, U32 timeout );
S32 MBIM_SendMessage( struct devUnit *unit, const U8 *message, U16 length, U64 start, U32 timeout );
S32 MBIM_Assemble( struct MBIMFragmentState *state, U8 *buffer, U32 capacity,
	const U8 *fragment, U32 length, U32 control_size, U32 header );
void MBIM_HandleIndication( struct devUnit *unit, const U8 *reply, U32 length );
U32 MBIM_Exchange( struct devUnit *unit, U32 type, U8 *request, U16 size, U32 timeout );
U32 MBIM_BeginExchange( struct devUnit *unit, U32 type, U8 *request, U16 size, U64 start, U32 timeout );
U16 MBIM_EncodeBasic( U8 *request, U32 cid, S32 set, const U8 *data, U16 size );
U32 MBIM_BasicResult( struct devUnit *unit, U32 cid, U32 length );
U32 MBIM_BasicCommand( struct devUnit *unit, U32 cid, S32 set, const U8 *data, U16 size, U32 timeout );
U16 MBIM_EncodeService( U8 *request, const U8 *service, U32 cid, S32 set, const U8 *data, U16 size );
S32 MBIM_ServiceResult( struct devUnit *unit, const U8 *service, U32 cid, U32 length, ULONG *status, U32 *payload );
U32 MBIM_BuildConnect( struct devUnit *unit, S32 activate, U8 *request );
U32 MBIM_FormatConnect( U8 *request, U32 session, U32 ip_type, S32 activate, const char *apn );
void MBIM_StreamCommand( struct devUnit *unit, struct IOSana2Req *request );
void MBIM_StreamReceive( struct devUnit *unit, U8 kind, U8 session, const U8 *data, U32 length );
void MBIM_StreamDeactivated( struct devUnit *unit, U8 session );
void MBIM_StreamIPChanged( struct devUnit *unit, U8 session, const U8 *reply, U32 length );
void MBIM_FreeStreams( struct devUnit *unit );
void MBIM_StreamPoll( struct devUnit *unit );
void MBIM_StreamResponse( struct devUnit *unit, const U8 *fragment, U32 length );
U32 MBIM_StreamReadBudget( struct devUnit *unit, U32 limit );
void MBIM_CancelStreamControl( struct devUnit *unit, U32 wire );
void MBIM_RecoveryResponse( struct devUnit *unit, const U8 *fragment, U32 length );
void MBIM_CollectReply( struct devUnit *unit, struct MBIMRecovery *state, const U8 *fragment, U32 length, U32 remaining );
U32 MBIM_RecoveryReadBudget( struct devUnit *unit, U32 limit );
void MBIM_CancelRecovery( struct devUnit *unit );
S32 MBIM_EncodeCredentials( U8 *request, U32 capacity, U32 *size );
void MBIM_ClearSecret( void *data, U32 size );
S32 MBIM_ActivateSession( struct devUnit *unit, U32 timeout );
S32 MBIM_ReadIPConfig( struct devUnit *unit );
S32 MBIM_ApplyIPConfig( struct devUnit *unit, const U8 *data, U32 length );
S32 MBIM_ConfigRange( U32 offset, U32 bytes, U32 length );
S32 MBIM_DecodeIPv4( struct MBIMIPConfig *config, const U8 *data, U32 length );
S32 MBIM_DecodeIPv6( struct MBIMIPConfig *config, const U8 *data, U32 length );
U32 MBIM_IPLength( const U8 *data, U32 size );
S32 MBIM_ResolveIPv6( struct devUnit *unit, const U8 *frame, U32 length, const U8 *modem );

#endif
