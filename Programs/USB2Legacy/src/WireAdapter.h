/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2LEGACY_WIRE_ADAPTER_H
#define USB2LEGACY_WIRE_ADAPTER_H

#include "Legacy.h"

#define WAMP_RPIPE_DESCRIPTOR 0x22
#define WAMP_RPIPE_DESCRIPTOR_SIZE 28
#define WAMP_RPIPE_RECIPIENT 0x05
#define WAMP_RPIPE_MAX_INDEX 0x0fff
#define WAMP_RPIPE_ABORT 14
#define WAMP_RPIPE_RESET 15
#define WAMP_RPIPE_IDLE 0x01
#define WAMP_RPIPE_PAUSED 0x02
#define WAMP_RPIPE_CONFIGURED 0x04

static inline U32
WAMP_Word( const U8 *bytes )
{
	return ( bytes[0] | ( (U32) bytes[1] << 8 ) );
}

S32 WAMP_PipeControl( struct USB2_Register *reg, U16 index, U8 request, U16 value );
S32 WAMP_PipeStatus( struct USB2_Register *reg, U16 index, U8 *status );
S32 WAMP_PipeDescriptor( struct USB2_Register *reg, U16 index, U8 *desc );
S32 WAMP_Transfer( struct USB2_Register *reg, const struct LegacyTarget *target, U16 index, int argc, char **argv );

#endif
