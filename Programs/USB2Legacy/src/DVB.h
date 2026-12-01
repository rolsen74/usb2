/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_DVB_H
#define USB2_LEGACY_DVB_H

#include "Legacy.h"

enum DVBTag
{
	DVB_SESSION = 0x90,
	DVB_OPEN_REQUEST = 0x91,
	DVB_OPEN_RESPONSE = 0x92,
	DVB_CLOSE_REQUEST = 0x95,
	DVB_CLOSE_RESPONSE = 0x96
};

enum DVBProfileMode
{
	DVB_PROFILE_RESOURCES,
	DVB_PROFILE_APPLICATION,
	DVB_PROFILE_CA_INFO
};

struct DVBMessage
{
	// Body and Payload borrow the input buffer. APDU fields apply to DVB_SESSION.
	const U8 *Body;
	const U8 *Payload;
	U32 PayloadSize;
	U32 APDU;
	U8 Tag;
};

S32 Legacy_DVBDecode( const U8 *data, U32 size, struct DVBMessage *message );
S32 Legacy_DVBWrite( struct USB2_EPResource *resource, U8 *data, U32 size );
S32 Legacy_DVBApplicationInfo( const U8 *data, U32 size );
S32 Legacy_DVBProfile( struct USB2_Register *reg, const struct LegacyTarget *target, enum DVBProfileMode mode );

#endif
