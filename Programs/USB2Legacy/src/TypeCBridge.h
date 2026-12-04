/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef USB2_LEGACY_TYPE_C_BRIDGE_H
#define USB2_LEGACY_TYPE_C_BRIDGE_H

#include "Legacy.h"

#define BRIDGE_NOTIFY_PPM 0x01
#define BRIDGE_SEND_PPM 0x01
#define PPM_RESET 0x01
#define PPM_CANCEL 0x02
#define PPM_ACK 0x04
#define PPM_ENABLE 0x05
#define PPM_CAPABILITY 0x06
#define PPM_CONNECTOR_CAPABILITY 0x07
#define PPM_GET_PDOS 0x10
#define PPM_STATUS 0x12
#define PPM_GET_ERROR_STATUS 0x13
#define PPM_NOT_SUPPORTED 0x02
#define PPM_CANCELLED 0x04
#define PPM_RESET_COMPLETED 0x08
#define PPM_BUSY 0x10
#define PPM_ACKNOWLEDGED 0x20
#define PPM_ERROR 0x40
#define PPM_COMPLETED 0x80
#define PPM_STATUS_SIZE 9U
#define PPM_ERROR_STATUS_LENGTH 16U
#define PPM_MAX_DATA 56U
#define PPM_PDO_SIZE 4U
#define PPM_PARTNER_PDOS ( 1U << 7 )
#define PPM_PDO_OFFSET_SHIFT 8
#define PPM_SOURCE_PDOS ( 1U << 18 )
#define PPM_PDO_COUNT_SHIFT 21
#define PPM_STATUS_MODE_MASK 0x07U
#define PPM_STATUS_PD 0x03U
#define PPM_STATUS_CONNECTED 0x08U
#define PPM_STATUS_PROVIDER 0x10U
#define BRIDGE_ATTR_PPM 1U
#define BRIDGE_ATTR_BILLBOARD 8U

struct BridgeWatch;

S32 Legacy_BridgeCommand( struct BridgeWatch *watch, U8 command, U32 parameters, U8 expected, U8 *data, U8 *actual );
S32 Legacy_BridgeRunQuery( struct BridgeWatch *watch, U32 connectors, int argc, char **argv );
void Legacy_BridgeShowError( U8 command, const U8 data[PPM_ERROR_STATUS_LENGTH] );
void Legacy_BridgeShowStatus( U32 connector, const U8 *data );
void Legacy_BridgeShowPDOPage( U32 connector, U32 offset, const char *kind, const U8 *data, U8 length, S32 source );
S32 Legacy_BridgePPM( struct USB2_Register *reg, const struct LegacyTarget *target, U32 connectors, int argc, char **argv );
S32 Legacy_BridgeBillboard( struct USB2_Register *reg, const struct LegacyTarget *target, U32 connectors, int argc, char **argv );

#endif
