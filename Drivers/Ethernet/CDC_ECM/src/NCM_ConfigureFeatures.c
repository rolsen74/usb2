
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

struct NCMFeatures
{
	U32 TXLSOMax;
	U32 MaximumCoalesced;
	S32 Medium;
	struct NCMPresenceCaps Presence[NCM_PRESENCE_TYPES];
	U16 Coalesce;
	U16 RSS;
	U8 Wake;
	struct NCMWakeCaps WakeCaps;
	U8 RXChecksum;
	U8 RXVLAN;
	U8 TXVLAN;
	U8 TXChecksum;
	U8 TXLSO;
};

// --

static S32
NCM_ParseFeatures( struct NCMFeatures *features, const U8 *data, U32 length )
{
	const U8 *descriptor;
	U32 size;
	U32 offset;
	U32 max_lso;
	U8 lso;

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
		else if ( ( descriptor[3] == 2 ) && ( size >= 5 ) && ( descriptor[4] <= USB2_NCM_WAKE_MDNS_RESPONDER ) )
		{
			switch ( descriptor[4] )
			{
				case USB2_NCM_WAKE_PATTERN:
					if ( size != 9 )
					{
						return ( FALSE );
					}
					features->WakeCaps.Patterns = MIN( CDC_Get16( descriptor + 5 ), 256 );
					features->WakeCaps.PatternBytes = MIN( CDC_Get16( descriptor + 7 ), ( 65535U - 6 ) * 8 / 9 );
					break;

				case USB2_NCM_WAKE_ANY_PACKET:
					if ( size != 7 )
					{
						return ( FALSE );
					}
					features->WakeCaps.PacketTypes = CDC_Get16( descriptor + 5 ) & 0x1f;
					break;

				case USB2_NCM_WAKE_TCP_UDP_PORT:
					if ( size != 7 )
					{
						return ( FALSE );
					}
					features->WakeCaps.TCPPorts = descriptor[5];
					features->WakeCaps.UDPPorts = descriptor[6];
					break;

				default:
					if ( size != 5 )
					{
						return ( FALSE );
					}
					break;
			}

			features->Wake |= 1U << descriptor[4];
		}
		else if ( descriptor[3] == 3 )
		{
			if ( ! NCM_ReadPresenceCaps( features->Presence, descriptor, size ) )
			{
				return ( FALSE );
			}
		}
		else if ( ( descriptor[3] == 4 ) && ( size == 5 ) && ( descriptor[4] == 2 ) )
		{
			features->TXVLAN = TRUE;
		}
		else if ( ( descriptor[3] == 4 ) && ( size == 7 ) && ( descriptor[4] == 0 ) )
		{
			features->TXChecksum |= descriptor[5] & ( NCM_TX_CAP_IP4 | NCM_TX_CAP_TRANSPORT );
		}
		else if ( ( descriptor[3] == 4 ) && ( size == 9 ) && ( descriptor[4] == 1 ) )
		{
			lso = descriptor[5] & NCM_TX_LSO_MASK;

			max_lso = (U32) CDC_Get16( descriptor + 7 ) * 1024;

			if ( ( lso ) && ( max_lso ) )
			{
				features->TXLSO |= lso;
				features->TXLSOMax = features->TXLSOMax ? MIN( features->TXLSOMax, max_lso ) : max_lso;
			}
		}
		else if ( ( descriptor[3] == 5 ) && ( size == 7 ) && ( descriptor[4] == 0 ) )
		{
			features->RXChecksum |= descriptor[5] & 0x0f;
		}
		else if ( ( descriptor[3] == 5 ) && ( size == 5 ) && ( descriptor[4] == 2 ) )
		{
			features->RXVLAN = TRUE;
		}
		else if ( ( descriptor[3] == 5 ) && ( size == 9 ) && ( descriptor[4] == 1 ) )
		{
			features->Coalesce = CDC_Get16( descriptor + 5 ) & NCM_RX_COALESCE_MASK;

			features->MaximumCoalesced = (U32) CDC_Get16( descriptor + 7 ) * 1024;
		}
		else if ( ( descriptor[3] == 5 ) && ( size == 7 ) && ( descriptor[4] == 3 ) )
		{
			features->RSS = CDC_Get16( descriptor + 5 ) & NCM_RX_RSS_MASK;
		}
	}

	return ( TRUE );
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

	memset( &features, 0, sizeof( features ) );

	features.Medium = -1;
	features.Wake = 0;
	features.RXChecksum = 0;
	features.RXVLAN = FALSE;
	features.TXVLAN = FALSE;
	features.TXChecksum = 0;
	features.TXLSO = 0;
	features.TXLSOMax = 0;
	unit->unit_NCMTxLSO = 0;
	unit->unit_NCMTxLSOMax = 0;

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
	unit->unit_NCMWakeCaps = features.WakeCaps;
	unit->unit_NCMRx.RSSSupported = features.RSS;
	unit->unit_NCMRx.MaximumCoalesced = MIN( features.MaximumCoalesced, unit->unit_NCMRx.MaximumCoalesced );
	unit->unit_NCMRx.CoalesceSupported = unit->unit_NCMRx.MaximumCoalesced ? features.Coalesce : 0;

	memcpy( unit->unit_NCMPresence, features.Presence, sizeof( features.Presence ) );
	unit->unit_NCMTxChecksum = features.TXChecksum;
	unit->unit_NCMTxLSO = features.TXLSO;
	unit->unit_NCMTxLSOMax = features.TXLSOMax;

	if ( features.Medium >= 0 )
	{
		NCM_ConfigureMedium( unit, features.Medium );
	}

	if ( ! unit->unit_NCMTxFCS )
	{
		return;
	}

	unit->unit_NCMTxVLAN = features.TXVLAN;

	if ( ( features.RXChecksum ) && ( ! NCM_SetRxOffload( unit, NCM_RX_OFFLOAD_CHECKSUM, features.RXChecksum, NULL ) ) )
	{
		unit->unit_NCMRxChecksum = features.RXChecksum;
	}

	if ( features.RXVLAN )
	{
		NCM_SetRxOffload( unit, NCM_RX_OFFLOAD_VLAN, 1, NULL );
	}
}

// --
