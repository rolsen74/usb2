/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_HEALTHCARE_H
#define USB2_HEALTHCARE_H

#include "Legacy.h"

#define PHDC_METADATA_CAPABILITY 0x01
#define PHDC_QOS_VERSION 1
#define PHDC_BULK_QOS 0x3e

struct PHDCEndpoint
{
	U8 Address;
	U8 Type;
	U8 QoSVersion;
	U8 QoS;
};

struct PHDCInterface
{
	struct PHDCEndpoint Endpoints[30];
	U32 Count;
	U16 StatusMask;
	U8 Format;
	U8 Capabilities;
};

S32 PHDC_LoadDescriptors( const struct LegacyTarget *target, U8 alternate, struct PHDCInterface *interface );
S32 PHDC_SendGroup( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, int argc, char **argv );
S32 PHDC_ReceiveGroup( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, U32 limit, const char *prefix, int argc, char **argv );
S32 PHDC_ReadInterrupt( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, U32 limit, const char *path );
S32 PHDC_RawBulk( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, U32 limit, const char *path, S32 read );

#endif
