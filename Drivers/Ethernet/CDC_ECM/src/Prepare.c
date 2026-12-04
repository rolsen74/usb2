
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static S32
DataAlternate( const U8 *config, U32 size, U8 member, U8 alternate, S32 protocol, S32 idle )
{
	U32 length;
	U32 count;
	U32 directions;
	S32 match;
	S32 found;

	count = 0;
	directions = 0;
	match = FALSE;
	found = FALSE;

	while ( size >= 2 )
	{
		length = config[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			return ( FALSE );
		}

		if ( config[1] == DSCTYPE_Interface )
		{
			match = ( length >= 9 ) && ( config[2] == member ) && ( config[3] == alternate );

			if ( match )
			{
				if ( ( found ) || ( config[5] != USBCLASS_CDC_Data ) ||
					( ( protocol >= 0 ) && ( ( config[6] ) || ( config[7] != protocol ) ) ) ||
					( config[4] != ( idle ? 0 : 2 ) ) )
				{
					return ( FALSE );
				}

				found = TRUE;
			}
		}
		else if ( ( match ) && ( config[1] == DSCTYPE_EndPoint ) )
		{
			if ( ( idle ) || ( length < 7 ) || ( ! EPADR_Dir_Number( config[2] ) ) || ( config[2] & 0x70 ) ||
				( ( config[3] & EPATT_Type_Mask ) != EPATT_Type_Bulk ) || ( ! ( CDC_Get16( config + 4 ) & 0x7ff ) ) )
			{
				return ( FALSE );
			}

			count++;
			directions |= ( config[2] & EPADR_Dir_Mask ) ? 1 : 2;
		}

		config += length;
		size -= length;
	}

	return ( ( ! size ) && ( found ) && ( idle || ( ( count == 2 ) && ( directions == 3 ) ) ) );
}

// --

static S32
DataAssociation( const U8 *config, U32 size, U8 control, U8 member )
{
	U32 first;
	U32 end;
	S32 contains_control;
	S32 contains_data;

	// ECM_Parse already validated descriptor lengths.
	while ( size )
	{
		if ( ( config[1] == DSCTYPE_Interface_Association ) && ( config[0] >= 8 ) )
		{
			first = config[2];
			end = first + config[3];
			contains_control = ( control >= first ) && ( control < end );
			contains_data = ( member >= first ) && ( member < end );

			if ( contains_control != contains_data )
			{
				return ( FALSE );
			}
		}

		size -= config[0];
		config += config[0];
	}

	return ( TRUE );
}

// --

static S32
ECM_Parse( struct devUnit *unit, const U8 *config, U32 size, U8 *data )
{
	const U8 *start;
	const U8 *ncm_iad;
	const U8 *mbim_iad;

	U32 length;
	U32 config_size;
	U32 external_size;
	U32 control;
	U32 member;
	U32 mbim_member;
	U32 iad_member;
	U32 mbim_iad_member;
	U8 iad_protocol;
	U32 segment;
	U8 protocol;
	S32 active;
	S32 mbim_alternate;

	start = config;
	config_size = size;
	control = unit->unit_USBInterface->IFC_Num;
	member = 256;
	mbim_member = 256;
	ncm_iad = NULL;
	mbim_iad = NULL;
	iad_member = 256;
	mbim_iad_member = 256;
	iad_protocol = 0;
	segment = 0;
	protocol = 0;
	active = FALSE;
	mbim_alternate = FALSE;

	while( size >= 2 )
	{
		length = config[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			return ( FALSE );
		}

		if ( config[1] == DSCTYPE_Interface )
		{
			active = ( ( length >= 9 ) && ( config[2] == control ) && ( ! config[3] ) );
			mbim_alternate = ( ( length >= 9 ) && ( config[2] == control ) && ( config[3] == 1 ) &&
				( config[5] == USBCLASS_CDC_Control ) && ( config[6] == CDC_SUBCLASS_MBIM ) && ( ! config[7] ) );

			if ( active )
			{
				unit->unit_CDCSubclass = config[6];
				protocol = config[7];

				if ( ( config[5] != USBCLASS_CDC_Control ) || ( config[7] == 0xff ) )
				{
					unit->unit_CDCSubclass = CDC_SUBCLASS_RNDIS;
				}
			}
		}
		else if ( ( config[1] == DSCTYPE_Interface_Association ) && ( length >= 8 ) &&
			( ( config[2] == control ) || ( config[2] + 1U == control ) ) &&
			( config[3] == 2 ) && ( config[4] == USBCLASS_CDC_Control ) )
		{
			if ( ( config[5] == CDC_SUBCLASS_NCM ) && ( config[2] == control ) )
			{
				if ( ( ncm_iad ) && ( ( length != ncm_iad[0] ) || ( memcmp( ncm_iad, config, length ) ) ) )
				{
					return ( FALSE );
				}

				ncm_iad = config;
				iad_member = control + 1;
				iad_protocol = config[6];
			}
			else if ( config[5] == CDC_SUBCLASS_MBIM )
			{
				if ( ( config[6] ) || ( ( mbim_iad ) &&
					( ( length != mbim_iad[0] ) || ( memcmp( mbim_iad, config, length ) ) ) ) )
				{
					return ( FALSE );
				}

				mbim_iad = config;
				mbim_iad_member = ( config[2] == control ) ? control + 1 : config[2];
			}
		}
		else if ( ( ( active ) || ( mbim_alternate ) ) && ( config[1] == 0x24 ) && ( length >= 3 ) )
		{
			if ( ( config[2] == 6 ) && ( length == 5 ) && ( config[3] == control ) )
			{
				if ( ( ( mbim_alternate ? mbim_member : member ) < 256 ) &&
					( ( mbim_alternate ? mbim_member : member ) != config[4] ) )
				{
					return ( FALSE );
				}

				if ( mbim_alternate )
				{
					mbim_member = config[4];
				}
				else
				{
					member = config[4];
				}
			}
			else if ( ( active ) && ( config[2] == 0x0f ) && ( length >= 13 ) )
			{
				unit->unit_ECMMAC = config[3];
				unit->unit_ECMStatistics = CDC_Get32( config + 4 ) & 0x1fffffff;
				segment = CDC_Get16( config + 8 );
				unit->unit_ECMMulticastFilters = CDC_Get16( config + 10 );
				unit->unit_ECMPowerFilters = config[12];
			}
			else if ( ( active ) && ( config[2] == 0x1a ) && ( length >= 6 ) )
			{
				unit->unit_NCMCapabilities = config[5];
			}
			else if ( ( config[2] == 0x1b ) && ( length >= 12 ) &&
				( ( mbim_alternate ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ) )
			{
				unit->unit_MBIMControlSize = CDC_Get16( config + 5 );
				unit->unit_MBIMMTU = CDC_Get16( config + 9 );
				unit->unit_MBIMMaxSegment = unit->unit_MBIMMTU;
				unit->unit_MBIMCapabilities = config[11];
			}
			else if ( ( config[2] == 0x1c ) && ( length >= 8 ) &&
				( ( mbim_alternate ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ) )
			{
				unit->unit_MBIMPreferredMTU = CDC_Get16( config + 6 );
			}
		}

		config += length;
		size -= length;
	}

	if ( ( ! size ) && ( unit->unit_CDCSubclass == CDC_SUBCLASS_EEM ) )
	{
		*data = control;

		return ( TRUE );
	}

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( iad_member < 256 ) )
	{
		if ( ( iad_protocol != protocol ) || ( ( member < 256 ) && ( member != iad_member ) ) )
		{
			return ( FALSE );
		}

		// Retain the protocol-zero IAD fallback used by older adapters.
		if ( ! protocol )
		{
			member = iad_member;
		}
	}

	if ( ( size ) || ( member >= 256 ) || ( member == control ) ||
		( ! DataAssociation( start, config_size, control, member ) ) )
	{
		return ( FALSE );
	}

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( mbim_member == member ) &&
		( DataAlternate( start, config_size, member, 2, 2, FALSE ) ) && ( MBIM_Prepare( unit ) ) )
	{
		unit->unit_CDCSubclass = CDC_SUBCLASS_MBIM;
		unit->unit_MBIMControlAlternate = 1;
	}
	else if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
	{
		if ( ( ( mbim_iad_member < 256 ) && ( mbim_iad_member != member ) ) || ( ! MBIM_Prepare( unit ) ) )
		{
			return ( FALSE );
		}
	}
	else if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( protocol == 0xfe ) )
	{
		if ( ( ! unit->unit_ECMMAC ) || ( segment < ETHERNET_MTU ) ||
			( ! NCM_ExternalDescriptors( start, config_size, control, NULL, 0, &external_size ) ) )
		{
			return ( FALSE );
		}

		unit->unit_NCMExternal = TRUE;
	}
	else if ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_RNDIS ) &&
		( ( ! unit->unit_ECMMAC ) || ( segment < ETHERNET_MTU ) ||
			( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( protocol ) ) ) )
	{
		return ( FALSE );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		if ( ! DataAlternate( start, config_size, member, 0, -1, FALSE ) )
		{
			return ( FALSE );
		}
	}
	else
	{
		if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
		{
			protocol = unit->unit_MBIMControlAlternate ? 1 : 2;
		}
		else
		{
			protocol = unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ? 1 : 0;
		}

		if ( ( ! DataAlternate( start, config_size, member, 0, protocol, TRUE ) ) ||
			( ! DataAlternate( start, config_size, member, 1, protocol, FALSE ) ) )
		{
			return ( FALSE );
		}
	}

	*data = member;

	return ( TRUE );
}

// --

S32
ECM_Prepare( struct devUnit *unit, U32 *number )
{
	struct USB2IFace *usb2;
	struct USB2_Interface *data;

	U8 *config;
	U32 size;
	U32 data_alternate;
	U8 member;
	S32 found;

	usb2 = unit->unit_IUSB2;
	unit->unit_CDCReceiveSize = 2048;
	unit->unit_CDCSendSize = ETHERNET_MTU;

	if ( ( usb2->USB2_Attr_Get( unit->unit_USBRegister->FKT_ID, USB2Tag_Attr_ConfigSize,
		& size, sizeof( size ) ) != sizeof( size ) ) || ( size < 9 ) || ( size > 65535 ) )
	{
		return ( FALSE );
	}

	config = IExec->AllocVecTags( size, TAG_END );

	if ( ! config )
	{
		return ( FALSE );
	}

	found = ( ( usb2->USB2_Attr_Get( unit->unit_USBRegister->FKT_ID, USB2Tag_Attr_ConfigDesc,
		config, size ) == size ) && ( ECM_Parse( unit, config, size, & member ) ) );

	IExec->FreeVec( config );

	if ( ! found )
	{
		return ( FALSE );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_EEM )
	{
		*number = member;
		unit->unit_CDCReceiveSize = 16384;
		unit->unit_CDCSendSize = ETHERNET_MTU + 8;
		unit->unit_ECMLink = TRUE;

		return ( TRUE );
	}

	data = usb2->USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, & unit->unit_USBRegister->FKT_ID,
		USB2Tag_Find_Class, USBCLASS_CDC_Data, USB2Tag_Find_InterfaceNumber, member, TAG_END );

	if ( ( ! data ) || ( ! usb2->USB2_Ifc_Claim( unit->unit_USBRegister, data ) ) )
	{
		return ( FALSE );
	}

	if ( unit->unit_CDCSubclass != CDC_SUBCLASS_RNDIS )
	{
		unit->unit_CDCData = data;
	}

	if ( ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ||
		( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) ) &&
		( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, data,
			unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ? USB2_IFC_ALT_FORCE : 0 ) ) )
	{
		return ( FALSE );
	}

	if ( ( unit->unit_MBIMControlAlternate ) &&
		( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, unit->unit_USBInterface, unit->unit_MBIMControlAlternate ) ) )
	{
		return ( FALSE );
	}

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( unit->unit_NCMCapabilities & NCM_HAS_EXTENDED ) )
	{
		unit->unit_ECMNotify = usb2->USB2_EPRes_ObtainTags( unit->unit_USBRegister,
			USB2Tag_EPRes_InterfaceNr, unit->unit_USBInterface->IFC_Num, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
			USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_AllowShortPackets, TRUE,
			USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

		if ( unit->unit_ECMNotify )
		{
			if ( ( NCM_Configure( unit, TRUE ) ) && ( usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, data, 1 ) ) )
			{
				unit->unit_CDCDataActive = TRUE;
				*number = member;
				unit->unit_ECMLink = FALSE;

				return ( TRUE );
			}

			usb2->USB2_EPRes_Release( unit->unit_ECMNotify );

			unit->unit_ECMNotify = NULL;

			if ( ! NCM_RestoreLegacy( unit ) )
			{
				return ( FALSE );
			}
		}
	}

	if ( ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ) &&
		( ! NCM_Configure( unit, FALSE ) ) )
	{
		return ( FALSE );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		unit->unit_CDCReceiveSize = RNDIS_RECEIVE_MAX;
		unit->unit_CDCSendSize = ETHERNET_MTU + RNDIS_HEADER + 1;
	}
	else
	{
		data_alternate = unit->unit_MBIMControlAlternate ? 2 : 1;

		if ( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, data, data_alternate ) )
		{
			return ( FALSE );
		}

		unit->unit_CDCDataActive = TRUE;
	}

	*number = member;

	unit->unit_ECMNotify = usb2->USB2_EPRes_ObtainTags( unit->unit_USBRegister,
		USB2Tag_EPRes_InterfaceNr, unit->unit_USBInterface->IFC_Num, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_AllowShortPackets, TRUE,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

	unit->unit_ECMLink = ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) ||
		( ( unit->unit_CDCSubclass == CDC_SUBCLASS_ECM ) && ( ! unit->unit_ECMNotify ) );

	return ( ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM ) && ( unit->unit_CDCSubclass != CDC_SUBCLASS_NCM ) ) || ( unit->unit_ECMNotify ) );
}

// --

void
ECM_Free( struct devUnit *unit )
{
	struct USB2IFace *usb2;

	U32 alternate;
	S32 restored;

	usb2 = unit->unit_IUSB2;

	if ( unit->unit_RNDISInitialized )
	{
		RNDIS_Halt( unit );
	}

	if ( unit->unit_ECMNotify )
	{
		CDC_StopNotify( unit );

		if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
		{
			MBIM_Close( unit );
		}

		usb2->USB2_EPRes_Release( unit->unit_ECMNotify );
	}

	if ( unit->unit_CDCData )
	{
		alternate = 0;
		restored = TRUE;

		if ( ( unit->unit_CDCNegotiating ) && ( ! unit->unit_CDCDataActive ) )
		{
			if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
			{
				restored = ! Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
					0x05, 0, unit->unit_USBInterface->IFC_Num, NULL, 0 );
			}
			else
			{
				alternate = USB2_IFC_ALT_FORCE;
			}
		}

		if ( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, unit->unit_CDCData, alternate ) )
		{
			restored = FALSE;
		}

		if ( ( unit->unit_MBIMControlAlternate ) &&
			( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, unit->unit_USBInterface, 0 ) ) )
		{
			restored = FALSE;
		}

		if ( ! restored )
		{
			IExec->DebugPrintF( "USB2 CDC: could not restore idle interface settings.\n" );
		}
	}
}

// --
