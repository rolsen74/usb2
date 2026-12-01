/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef USB2_LEGACY_TYPE_C_BRIDGE_H
#define USB2_LEGACY_TYPE_C_BRIDGE_H

#include "Legacy.h"

#define BRIDGE_NOTIFY_PPM 0x01
#define BRIDGE_SEND_PPM 0x01
#define PPM_ACK 0x04
#define PPM_ENABLE 0x05
#define PPM_STATUS 0x12
#define PPM_BUSY 0x10
#define PPM_ACKNOWLEDGED 0x20
#define PPM_ERROR 0x40
#define PPM_COMPLETED 0x80
#define PPM_STATUS_SIZE 9U

void Legacy_BridgeShowStatus( U32 connector, const U8 *data );
S32 Legacy_BridgeWatch( struct USB2_Register *reg, const struct LegacyTarget *target, U32 connectors, int argc, char **argv );

#endif
