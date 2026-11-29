
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef CDC_ECM_WIRED_CHIP_H
#define CDC_ECM_WIRED_CHIP_H

#define WIRED_CHIP_FIELDS \
	struct USB2_EPResource *unit_ECMNotify; \
	U8 unit_ECMLink; \
	U8 unit_ECMPending; \
	U8 unit_ECMMAC; \
	U8 unit_CDCSubclass; \
	U8 unit_NCMCapabilities; \
	U16 unit_NCMSequence; \
	U16 unit_NCMNDP; \
	U16 unit_NCMFrame; \
	U32 unit_CDCReceiveSize; \
	U32 unit_CDCSendSize; \
	U32 unit_RNDISRequest; \
	U64 unit_RNDISActivity;

#define WIRED_ADAPTER USB2ETH_ADAPTER_UNKNOWN
#define WIRED_NAME "CDC ECM"
#define WIRED_ANY_INTERFACE
#define WIRED_RX_REQUEST_COUNT 3
#define WIRED_TX_REQUEST_COUNT 3
#define WIRED_RX_BUFFER_SIZE ( unit->unit_CDCReceiveSize )
#define WIRED_TX_HEADER_SIZE 0
#define WIRED_TX_BUFFER_SIZE ( unit->unit_CDCSendSize )
#define WIRED_TX_ZLP
#define WIRED_RESET_RX(unit) ( (void) (unit) )
#define WIRED_PREPARE_USB ECM_Prepare
#define WIRED_FREE_USB ECM_Free

#define CDC_SUBCLASS_ECM 0x06
#define CDC_SUBCLASS_EEM 0x0c
#define CDC_SUBCLASS_NCM 0x0d
#define CDC_SUBCLASS_RNDIS 0xff
#define RNDIS_HEADER 44
#define RNDIS_RECEIVE_MAX 16384

struct devUnit;

S32 ECM_Prepare( struct devUnit *unit, U32 *number );
void ECM_Free( struct devUnit *unit );
S32 RNDIS_Setup( struct devUnit *unit );
S32 RNDIS_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 RNDIS_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
void RNDIS_Status( struct devUnit *unit );
void RNDIS_Activity( struct devUnit *unit );
void RNDIS_Keepalive( struct devUnit *unit );
S32 EEM_Setup( struct devUnit *unit );
S32 EEM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 EEM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );
U32 EEM_CRC( const U8 *buffer, U32 length );
S32 NCM_Configure( struct devUnit *unit );
S32 NCM_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 NCM_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );

static inline U16
CDC_Get16( const U8 *data )
{
	return ( (U16) data[0] | ( (U16) data[1] << 8 ) );
}

static inline U32
CDC_Get32( const U8 *data )
{
	return ( (U32) CDC_Get16( data ) | ( (U32) CDC_Get16( data + 2 ) << 16 ) );
}

static inline void
CDC_Put16( U8 *data, U16 value )
{
	data[0] = value;
	data[1] = value >> 8;
}

static inline void
CDC_Put32( U8 *data, U32 value )
{
	CDC_Put16( data, value );
	CDC_Put16( data + 2, value >> 16 );
}

#endif
