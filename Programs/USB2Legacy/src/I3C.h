/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_I3C_H
#define USB2_LEGACY_I3C_H

#define I3C_STATE_FLAGS ( GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM )
#define I3C_CLEAR_FEATURE 0x01
#define I3C_SET_FEATURE 0x03
#define I3C_INITIALIZE_BUS 0x05
#define I3C_SET_TARGET_CONFIG 0x07
#define I3C_CHANGE_ADDRESS 0x08
#define I3C_GET_ADDRESS_RESULT 0x09
#define I3C_CANCEL_RESUME 0x0b
#define I3C_IBI_CREDITS 0x0c
#define I3C_DISCOVER 0x0d
#define I3C_ABORT 0x0e
#define I3C_CLASS_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )
#define I3C_BUS_INITIALIZATION_STATUS 1
#define I3C_ADDRESS_CHANGE_STATUS 2
#define I3C_BUS_ERROR 3
#define I3C_IBI_STATUS 4
#define I3C_CONTROLLER_EVENT 5
#define I3C_NACK_STATUS 6
#define I3C_DEVICE_STATUS 7
#define I3C_DISCOVERY_STATUS 8
#define I3C_CAP_HANDOFF 0x10
#define I3C_CAP_HOT_JOIN 0x20
#define I3C_CAP_IBI 0x40
#define I3C_CAP_AUTO_INIT 0x80
#define I3C_DESC_PRIMARY 0x02
#define I3C_DESC_TARGET 0x04
#define I3C_DESC_SECONDARY 0x08
#define I3C_DESC_CREDITS 0x10
#define I3C_DESC_I2C 0x20
#define I3C_GET_CAPABILITY 0x04
#define I3C_GET_TARGETS 0x06
#define I3C_GET_BUFFER_AVAILABLE 0x0a
#define I3C_CLASS_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define I3C_CONTROLLER 1
#define I3C_TARGET_ENTRY_SIZE 16U

struct I3CEvents
{
	U8 *Data;
	USB2_ID Interface;
	U32 Length;
	U32 Sequence;
	U32 PendingOffset;
	U32 Flags;
	U8 Address;
	U8 CompletedAddress;
	U8 CreditAddress;
	U8 WaitAddress;
	S32 Waiting;
	S32 WaitPending;
	S32 Pending;
	S32 Completed;
	S32 CompletedPending;
	S32 CreditConfirmed;
};

struct I3CCapabilities
{
	U32 CustomRate[2];
	U32 I2CCustomRate[3];
	U16 MIPIMajor;
	U16 MIPIMinor;
	U16 DisCoMajor;
	U16 DisCoMinor;
	U8 Role;
	U8 DataType;
	U8 ControllerFlags;
	U8 Modes;
	U8 Rates;
	U8 I2CRates;
	U8 PendingRead;
	S32 Usable;
	S32 Basic;
	S32 Partial;
};

U8 *Legacy_I3CReadTable( struct USB2_Register *reg, U16 number, U8 request, U32 *size );
S32 Legacy_I3CReadCapabilities( struct USB2_Register *reg, U16 number, struct I3CCapabilities *capabilities );
S32 Legacy_I3CBufferAvailable( struct USB2_Register *reg, U16 number, U32 *size );
S32 Legacy_I3CPrivate( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv );

U32 Legacy_I3CWord( const U8 *data );
U32 Legacy_I3CDWord( const U8 *data );
void Legacy_I3CPutDWord( U8 *data, U32 value );
U64 Legacy_I3CNow( void );
S32 Legacy_I3CTargetAddress( U32 address );
S32 Legacy_I3CListTargets( struct USB2_Register *reg, U16 number, S32 details );
S32 Legacy_I3CReadEvent( struct USB2_EPResource *resource, U8 *event, U32 timeout );
S32 Legacy_I3CWaitEvent( struct USB2_Register *reg, const struct LegacyTarget *target,
	struct USB2_EPResource *resource, U8 type, U16 *code );
S32 Legacy_I3CClearEvents( USB2_ID interface );
S32 Legacy_I3CReadFrame( struct USB2_EPResource *in, U8 *response, U32 capacity, U64 deadline );
U32 Legacy_I3CFrameCapacity( struct USB2_EPResource *in, U32 limit );
S32 Legacy_I3CRaw( struct USB2_Register *reg, const struct LegacyTarget *target, char **argv, S32 vendor );
S32 Legacy_I3CControlCommand( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_I3CPrepare( struct USB2_Register *reg, struct LegacyTarget *target, S32 reset );
S32 Legacy_I3CName( USB2_ID interface, const char *kind, char *name, U32 size );
S32 Legacy_I3CBlocked( USB2_ID interface );
S32 Legacy_I3CRecord( USB2_ID interface, U16 first, U8 count );
S32 Legacy_I3CRecordProgress( USB2_ID interface, U16 first, U8 count, U16 matched );
S32 Legacy_I3CForget( USB2_ID interface );
S32 Legacy_I3CRecovery( struct USB2_Register *reg, const struct LegacyTarget *target, const char *verb );
S32 Legacy_I3CBulkEvent( struct I3CEvents *events, const U8 *data, U32 size );
S32 Legacy_I3CWatch( struct USB2_Register *reg, const struct LegacyTarget *target, S32 continuous );
S32 Legacy_I3CCredits( struct USB2_Register *reg, const struct LegacyTarget *target, U8 address, U16 count, S32 increment );

#endif
