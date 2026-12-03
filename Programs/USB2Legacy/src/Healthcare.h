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
#define PHDC_PREAMBLE_HEADER 20
#define PHDC_MAX_GROUP 255
#define PHDC_STATIC_METADATA_MAX 253
#define PHDC_SPECIALIZATIONS_MAX 125

struct PHDCEndpoint
{
	U8 Address;
	U8 Type;
	U8 QoSVersion;
	U8 QoS;
	U8 StaticMetadataLength;
	U8 HasStaticMetadata;
	U8 StaticMetadata[PHDC_STATIC_METADATA_MAX];
};

struct PHDCInterface
{
	struct PHDCEndpoint Endpoints[30];
	U32 Count;
	U8 Format;
	U8 Capabilities;
	U8 MetadataUsable;
	U8 HasSpecializations;
	U8 SpecializationCount;
	U16 Specializations[PHDC_SPECIALIZATIONS_MAX];
};

S32 PHDC_DataStatus( struct USB2_Register *reg, U16 number );
S32 PHDC_MetadataMode( struct USB2_Register *reg, U16 number, S32 enable );
S32 PHDC_AlternateEmpty( const struct LegacyTarget *target, U8 alternate );
S32 PHDC_ListAlternates( const struct LegacyTarget *target, U8 active, struct PHDCInterface *interface );
S32 PHDC_Session( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCInterface *interface, const char *mode );
S32 PHDC_ValidQoS( const struct PHDCEndpoint *pipe, U32 qos );
S32 PHDC_LoadFile( const char *path, U8 *data, U32 limit );
S32 PHDC_SaveFile( const char *path, const U8 *data, U32 length );
S32 PHDC_ResetGroup( struct USB2_Register *reg, const struct PHDCEndpoint *pipe,
	struct USB2_EPResource *resource, U8 *data );
S32 PHDC_ValidPreamble( const struct PHDCEndpoint *pipe, const U8 *data, S32 actual, U32 packet );
void PHDC_BuildPreamble( U8 *data, U8 count, U8 qos, U8 opaque );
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
