/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_I3C_H
#define USB2_LEGACY_I3C_H

#define I3C_GET_CAPABILITY 0x04
#define I3C_GET_TARGETS 0x06
#define I3C_GET_BUFFER_AVAILABLE 0x0a
#define I3C_CLASS_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define I3C_CONTROLLER 1
#define I3C_TARGET_ENTRY_SIZE 16U

struct I3CCapabilities
{
	U32 CustomRate[2];
	U8 Role;
	U8 DataType;
	U8 ControllerFlags;
	U8 Modes;
	U8 Rates;
	S32 Basic;
	S32 Partial;
};

U8 *Legacy_I3CReadTable( struct USB2_Register *reg, U16 number, U8 request, U32 *size );
S32 Legacy_I3CReadCapabilities( struct USB2_Register *reg, U16 number, struct I3CCapabilities *capabilities );
S32 Legacy_I3CBufferAvailable( struct USB2_Register *reg, U16 number, U32 *size );
S32 Legacy_I3CPrivate( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );

#endif
