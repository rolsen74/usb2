
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

#include <devices/usb2env.h>
#include <interfaces/usb2ncm.h>

// --

#define NCM_RX_OFFLOAD_SELECTOR 0x0500
#define NCM_RX_OFFLOAD_CHECKSUM 0x0000
#define NCM_RX_OFFLOAD_VLAN 0x0200

struct NCMFeatures
{
	S32 Medium;
	U8 Wake;
	U8 RXChecksum;
	U8 RXVLAN;
	U8 TXVLAN;
	U8 TXChecksum;
};

// --

static S32
NCM_ParseFeatures( struct NCMFeatures *features, const U8 *data, U32 length )
{
	const U8 *descriptor;
	U32 size;
	U32 offset;

	for( offset = 5; offset < length; offset += size )
	{
		descriptor = data + offset;
		size = descriptor[0];

		if ( ( size < 4 ) || ( size > length - offset ) )
		{
			return ( FALSE );
		}

		if ( ( descriptor[1] != 0x24 ) || ( descriptor[2] != 0x1e ) )
		{
			continue;
		}

		if ( ( descriptor[3] == 1 ) && ( size == 14 ) &&
			( descriptor[4] <= 1 ) && ( descriptor[5] & 1 ) )
		{
			if ( features->Medium >= 0 )
			{
				return ( FALSE );
			}

			features->Medium = descriptor[4];
		}
		else if ( ( descriptor[3] == 2 ) && ( size == 5 ) && ( descriptor[4] <= USB2_NCM_WAKE_MAGIC_PACKET ) )
		{
			features->Wake |= 1U << descriptor[4];
		}
		else if ( ( descriptor[3] == 4 ) && ( size == 5 ) && ( descriptor[4] == 2 ) )
		{
			features->TXVLAN = TRUE;
		}
		else if ( ( descriptor[3] == 4 ) && ( size == 7 ) && ( descriptor[4] == 0 ) )
		{
			features->TXChecksum |= descriptor[5] & ( NCM_TX_CAP_IP4 | NCM_TX_CAP_TRANSPORT );
		}
		else if ( ( descriptor[3] == 5 ) && ( size == 7 ) && ( descriptor[4] == 0 ) )
		{
			features->RXChecksum |= descriptor[5] & 0x0f;
		}
		else if ( ( descriptor[3] == 5 ) && ( size == 5 ) && ( descriptor[4] == 2 ) )
		{
			features->RXVLAN = TRUE;
		}
	}

	return ( TRUE );
}

// --

static S32
NCM_SetReceiveFeature( struct devUnit *unit, U16 feature, U16 value )
{
	U8 data[2];
	U16 interface;

	interface = unit->unit_USBInterface->IFC_Num | NCM_RX_OFFLOAD_SELECTOR;

	CDC_Put16( data, value );

	return ( ! Wired_ControlRequest( unit, 0x21, NCM_SET_EXTENDED_FEATURE, feature, interface, data, sizeof( data ) ) );
}

// --

void
NCM_ConfigureFeatures( struct devUnit *unit )
{
	struct NCMFeatures features;

	char optin[2];
	U8 header[5];
	U8 *data;
	U16 interface;
	U16 length;
	S32 valid;

	interface = unit->unit_USBInterface->IFC_Num;
	features.Medium = -1;
	features.Wake = 0;
	features.RXChecksum = 0;
	features.RXVLAN = FALSE;
	features.TXVLAN = FALSE;
	features.TXChecksum = 0;

	unit->unit_NCMTxFCS = ( ( IDOS->GetVar( USB2_ENV( "USB2-NCM-Offloads" ), optin, sizeof( optin ),
		GVF_GLOBAL_ONLY | GVF_BINARY_VAR ) == 1 ) && ( optin[0] == '1' ) );

	if ( ( Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_CAPABILITIES, 0, interface, header, sizeof( header ) ) ) ||
		( header[0] != sizeof( header ) ) || ( header[1] != 0x24 ) || ( header[2] != 0x1d ) )
	{
		return;
	}

	length = CDC_Get16( header + 3 );

	if ( length <= sizeof( header ) )
	{
		return;
	}

	data = IExec->AllocVecTags( length, TAG_END );

	if ( ! data )
	{
		return;
	}

	valid = ( ( ! Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_CAPABILITIES, 0, interface, data, length ) ) &&
		( ! memcmp( header, data, sizeof( header ) ) ) && ( NCM_ParseFeatures( & features, data, length ) ) );

	IExec->FreeVec( data );

	if ( ! valid )
	{
		return;
	}

	unit->unit_NCMWake = features.Wake;
	unit->unit_NCMTxChecksum = features.TXChecksum;

	if ( features.Medium >= 0 )
	{
		NCM_ConfigureMedium( unit, features.Medium );
	}

	if ( ! unit->unit_NCMTxFCS )
	{
		return;
	}

	unit->unit_NCMTxVLAN = features.TXVLAN;

	if ( ( features.RXChecksum ) && ( NCM_SetReceiveFeature( unit, NCM_RX_OFFLOAD_CHECKSUM, features.RXChecksum ) ) )
	{
		unit->unit_NCMRxChecksum = features.RXChecksum;
	}

	if ( features.RXVLAN )
	{
		NCM_SetReceiveFeature( unit, NCM_RX_OFFLOAD_VLAN, 1 );
	}
}

// --
