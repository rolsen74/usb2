/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_MCTP_H
#define USB2_LEGACY_MCTP_H

#define MCTP_USB_HEADER 4
#define MCTP_USB_PACKET 512
#define MCTP_SPAN_BUFFER 8192
#define MCTP_MAX_FRAME 8191
#define MCTP_FILE_LIMIT ( 1024U * 1024U )
#define MCTP_EID_MIN 8
#define MCTP_EID_MAX 254
#define MCTP_UUID_SIZE 16
#define MCTP_MT2 300000U
#define MCTP_MT3 100000U
#define MCTP_RETRIES 2
#define MCTP_CONTROL_HEADER 11U
#define MCTP_REQUEST_MAX ( MCTP_CONTROL_HEADER + 6 )
#define MCTP_PREPARE 0x0b
#define MCTP_DISCOVER 0x0c
#define MCTP_NOTIFY 0x0d
#define MCTP_SET_EID 0x01
#define MCTP_GET_EID 0x02
#define MCTP_GET_UUID 0x03
#define MCTP_GET_VERSION 0x04
#define MCTP_BASE_VERSION 0xff
#define MCTP_VERSION_TYPE_MAX 0x7d
#define MCTP_GET_TYPES 0x05
#define MCTP_GET_VENDOR_SUPPORT 0x06
#define MCTP_RESOLVE_EID 0x07
#define MCTP_ALLOCATE_EIDS 0x08
#define MCTP_UPDATE_ROUTES 0x09
#define MCTP_GET_ROUTING_TABLE 0x0a
#define MCTP_QUERY_HOP 0x0f
#define MCTP_GET_NETWORK_ID 0x0e
#define MCTP_QUERY_RATE_LIMIT 0x11
#define MCTP_QUERY_RECOVERY 0x1c
#define MCTP_RECOVER 0x1d
#define MCTP_BROADCAST 0xff
#define MCTP_SINGLE 0xc0
#define MCTP_TAG_OWNER 0x08
#define MCTP_REQUEST 0x80
#define MCTP_DATAGRAM 0x40
#define MCTP_INSTANCE_MASK 0x1f
#define MCTP_TAG_MASK 0x07
#define MCTP_ASSIGNMENT_STATUS 0x30

enum MCTPControlMode
{
	MCTP_CONTROL_EID,
	MCTP_CONTROL_UUID,
	MCTP_CONTROL_NETWORK_ID,
	MCTP_CONTROL_TYPES,
	MCTP_CONTROL_VERSION,
	MCTP_CONTROL_RATE_LIMIT,
	MCTP_CONTROL_VENDOR_SUPPORT,
	MCTP_CONTROL_ROUTING_TABLE,
	MCTP_CONTROL_RECOVERY_ACTIONS,
	MCTP_CONTROL_RECOVER
};

U32 Legacy_MCTPFrameLength( const U8 *data, S32 legacy );
S32 Legacy_MCTPValidFrames( const U8 *data, U32 size, S32 spanning, S32 *legacy );
void Legacy_MCTPFrameHeader( U8 *data, U32 size );
S32 Legacy_MCTPRead( struct USB2_EPResource *resource, U8 **buffer, U64 deadline, S32 spanning );
S32 Legacy_MCTPWrite( struct USB2_EPResource *resource, U8 *data, U32 size, U32 timeout, S32 spanning );
S32 Legacy_MCTPSelect( struct USB2_Register *reg, const struct LegacyTarget *target, U8 *previous );
U64 Legacy_MCTPNow( void );
U8 Legacy_MCTPRequest( U8 *packet, U8 owner, U8 command, U8 destination, U8 endpoint, U8 instance, U8 tag );
S32 Legacy_MCTPIsNotify( const U8 *packet, U8 owner );
void Legacy_MCTPNotifyReply( U8 *reply, const U8 *packet, U8 owner );
S32 Legacy_MCTPMatch( struct LegacyTarget *target );
S32 Legacy_MCTPControl( struct USB2_EPResource *in, struct USB2_EPResource *out, U8 owner, U8 endpoint,
	enum MCTPControlMode mode, U8 selector, S32 spanning );

#endif
