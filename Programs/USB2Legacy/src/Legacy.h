/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_H
#define USB2_LEGACY_H

#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEGACY_LIMIT 65535U
#define LEGACY_TIMEOUT 2000000U
#define LEGACY_WIRE_ADAPTER_DESC 0x21

enum LegacyMode
{
	LEGACY_ACTIVESYNC = 1,
	LEGACY_PALM,
	LEGACY_WAMP,
	LEGACY_CBAF,
	LEGACY_CONTENT_SECURITY,
	LEGACY_HEALTHCARE,
	LEGACY_BRIDGE,
	LEGACY_MCTP,
	LEGACY_I3C,
	LEGACY_IRDA,
	LEGACY_RECOVERY,
	LEGACY_OBMF,
	LEGACY_VISION,
	LEGACY_VISION_EVENT,
	LEGACY_VISION_STREAM,
	LEGACY_AMP,
	LEGACY_DVBCI,
	LEGACY_DVBMEDIA,
	LEGACY_GDB,
	LEGACY_RNDIS,
	LEGACY_IPP,
	LEGACY_EHSET,
	LEGACY_UVC,
	LEGACY_ICCD,
	LEGACY_ICCD_B,
	LEGACY_NCM,
	LEGACY_BULK_DISPLAY
};

struct LegacyTarget
{
	struct USB2_Interface Interface;
	struct USB2_Device_Desc Device;
	U8 Protocol;
	U8 Alternate;
	U8 MCTPSpanning;
	U8 Adapter[13];
	U8 Inputs[16];
	U8 Outputs[16];
	U8 InputCount;
	U8 OutputCount;
	U8 InterruptIn;
	U8 ICCDAPDU;
	U16 I3CVersion;
	U16 I3CAttributes;
	U32 ICCDAPDULimit;
	U32 ICCDBlockLimit;
};

enum LegacyDVBMember
{
	LEGACY_DVB_COMMAND = 1,
	LEGACY_DVB_MEDIA,
	LEGACY_DVB_EEM
};

enum LegacySCSIVPD
{
	LEGACY_SCSI_SERIAL = 0x80,
	LEGACY_SCSI_DESIGNATORS = 0x83,
	LEGACY_SCSI_BLOCK_LIMITS = 0xb0,
	LEGACY_SCSI_BLOCK_CHARACTERISTICS = 0xb1,
	LEGACY_SCSI_PROVISIONING = 0xb2,
	LEGACY_SCSI_CACHING = 0x100
};

enum LegacyRNDISMode
{
	LEGACY_RNDIS_OIDS,
	LEGACY_RNDIS_LINK,
	LEGACY_RNDIS_PHYSICAL_MEDIUM,
	LEGACY_RNDIS_FRAME_LIMITS,
	LEGACY_RNDIS_HARDWARE_STATUS,
	LEGACY_RNDIS_STATION_ADDRESSES,
	LEGACY_RNDIS_PACKET_COUNTERS,
	LEGACY_RNDIS_VENDOR_INFO,
	LEGACY_RNDIS_MEDIA,
	LEGACY_RNDIS_MULTICAST_CAPACITY,
	LEGACY_RNDIS_SIGNAL,
	LEGACY_RNDIS_ASSOCIATION,
	LEGACY_RNDIS_NETWORK_TYPES,
	LEGACY_RNDIS_INFRASTRUCTURE
};

struct LegacyDVBFunction
{
	U8 FirstInterface;
	U8 InterfaceCount;
	U8 Members[256];
	S32 Command;
	S32 EEM;
};

S32 Legacy_Match( struct LegacyTarget *target, U8 base_class, U8 subclass, S32 protocol, S32 device_code, S32 alternate );
S32 Legacy_ICCDMatch( struct LegacyTarget *target, U8 protocol );
S32 Legacy_FunctionDescriptor( const struct LegacyTarget *target, U8 *buffer, U32 minimum );
U8 *Legacy_Config( const USB2_ID *id, U32 *size );
S32 Legacy_PrinterID( const char *unitText );
S32 Legacy_SCSIVPD( const char *unit_text, enum LegacySCSIVPD page );
S32 Legacy_Number( const char *text, U32 limit, U32 *number );
S32 Legacy_Control( struct USB2_Register *reg, U8 type, U8 code, U16 value, U16 index, U8 *bytes, U16 length );
struct USB2_IORequest *Legacy_PrepareControl( struct USB2_Register *reg, U8 type, U8 code, U16 value,
	U16 index, U8 *bytes, U16 length, U32 timeout );
S32 Legacy_ControlTimeout( struct USB2_Register *reg, U8 type, U8 code, U16 value, U16 index,
	U8 *bytes, U16 length, U32 timeout );
S32 Legacy_NCMControl( struct USB2_Register *reg, const struct LegacyTarget *target, U8 *capabilities );
S32 Legacy_NCMParameterCommand( const char *command );
S32 Legacy_NCMParameters( struct USB2_Register *reg, const struct LegacyTarget *target, const char *command );
S32 Legacy_NCMCapabilities( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_ICCDStatus( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_ICCDAtr( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_ICCDAPDU( struct USB2_Register *reg, const struct LegacyTarget *target, const char *text );
S32 Legacy_ICCDAExtended( struct USB2_Register *reg, const struct LegacyTarget *target, const char *path );
S32 Legacy_ICCDBEvent( struct USB2_Register *reg, const struct LegacyTarget *target, U32 watch_seconds );
S32 Legacy_ICCDBAtr( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_ICCDBAPDU( struct USB2_Register *reg, const struct LegacyTarget *target, const char *text );
S32 Legacy_ICCDBExtended( struct USB2_Register *reg, const struct LegacyTarget *target, const char *path );
S32 Legacy_ICCDPowerOffStatus( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_Sync( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_ContentSecurityValid( const struct LegacyTarget *target );
S32 Legacy_ContentSecurity( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
struct USB2_EPResource *Legacy_BulkEndpoint( struct USB2_Register *reg, U32 number, U8 endpoint );
S32 Legacy_BulkTransferTimeout( struct USB2_EPResource *resource, U8 *buffer, U32 size, S32 read, U32 timeout );
S32 Legacy_BulkTransferIO( struct USB2_EPResource *resource, U8 *buffer, U32 size, S32 read, U32 timeout );
S32 Legacy_IPP( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_BulkTransfer( struct USB2_EPResource *resource, U8 *buffer, U32 size, S32 read );
U64 Legacy_VisionLE( const U8 *bytes, U32 count );
S32 Legacy_VisionStream( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_UVCAutoExposure( struct USB2_Register *reg, const struct LegacyTarget *target,
	const char *terminal_text, const char *set_text );
S32 Legacy_UVCExposure( struct USB2_Register *reg, const struct LegacyTarget *target,
	const char *terminal_text, S32 show_range, const char *set_text );
S32 Legacy_UVCAutofocus( struct USB2_Register *reg, const struct LegacyTarget *target,
	const char *terminal_text, const char *set_text );
S32 Legacy_BulkDisplay( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_UVCProcessingCommand( const char *command, S32 write );
S32 Legacy_UVCProcessing( struct USB2_Register *reg, const struct LegacyTarget *target, const char *command,
	const char *unit_text, const char *set_text );
S32 Legacy_VisionEvent( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_Vision( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_OBMF( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_Recovery( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
struct USB2_EPResource *Legacy_InterruptInput( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_InterruptRead( struct USB2_EPResource *resource, U8 *data, U32 length );
S32 Legacy_InterruptTransfer( struct USB2_EPResource *resource, U8 *data, U32 length, S32 read );
S32 Legacy_RNDIS( struct USB2_Register *reg, const struct LegacyTarget *target, enum LegacyRNDISMode mode );
S32 Legacy_EHSET( void );
S32 Legacy_GDB( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_DVBDiscover( const struct LegacyTarget *target, struct LegacyDVBFunction *function );
S32 Legacy_DVBMedia( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_DVBCI( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
#define AMP_EVENT_SIZE 257U
U64 Legacy_AMPNow( void );
S32 Legacy_AMPAttached( struct USB2_Register *reg, S32 *detached );
S32 Legacy_AMPReadEvent( struct USB2_Register *reg, struct USB2_EPResource *resource,
	U8 *event, U64 deadline, S32 *detached, S32 *interrupted, S32 *desynced );
S32 Legacy_AMP( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 Legacy_AMPSession( struct USB2_Register *reg, const struct LegacyTarget *target, const char *scriptPath );
S32 Legacy_IrDA( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_I3C( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_MCTP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_MCTPOwner( const char *owner, const char *first, const char *last, S32 bridge );
S32 Legacy_BridgeMatch( struct LegacyTarget *target );
S32 Legacy_Bridge( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_Healthcare( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_ExchangeFiles( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv, U32 pair );
S32 Legacy_CBAF( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_WAMP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv );
S32 Legacy_PalmOpen( struct USB2_Register *reg, struct LegacyTarget *target, S32 select_endpoints );
void Legacy_PalmClose( struct USB2_Register *reg );
void Legacy_Unregister( struct USB2_Register *reg );

#endif
