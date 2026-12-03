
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
ECM_Parse( struct devUnit *unit, const U8 *config, U32 size, U8 *data )
{
	const U8 *start;

	U32 length;
	U32 config_size;
	U32 external_size;
	U32 control;
	U32 member;
	U32 mbim_member;
	U32 iad_member;
	U32 segment;
	U8 protocol;
	S32 active;
	S32 mbim_alternate;

	start = config;
	config_size = size;
	control = unit->unit_USBInterface->IFC_Num;
	member = 256;
	mbim_member = 256;
	iad_member = 256;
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
			( config[2] == control ) && ( config[3] == 2 ) && ( config[4] == USBCLASS_CDC_Control ) &&
			( config[5] == CDC_SUBCLASS_NCM ) && ( ! config[6] ) )
		{
			iad_member = control + 1;
		}
		else if ( ( ( active ) || ( mbim_alternate ) ) && ( config[1] == 0x24 ) && ( length >= 3 ) )
		{
			if ( ( config[2] == 6 ) && ( length == 5 ) && ( config[3] == control ) )
			{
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
		if ( ( member < 256 ) && ( member != iad_member ) )
		{
			return ( FALSE );
		}

		member = iad_member;
	}

	if ( ( size ) || ( member >= 256 ) || ( member == control ) )
	{
		return ( FALSE );
	}

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) && ( mbim_member == member ) &&
		( MBIM_Prepare( unit ) ) )
	{
		unit->unit_CDCSubclass = CDC_SUBCLASS_MBIM;
		unit->unit_MBIMControlAlternate = 1;
	}
	else if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
	{
		if ( ! MBIM_Prepare( unit ) )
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

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) )
	{
		unit->unit_CDCData = data;
	}

	if ( ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ) &&
		( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, data, 0 ) ) )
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
	}

	*number = member;

	unit->unit_ECMNotify = usb2->USB2_EPRes_ObtainTags( unit->unit_USBRegister,
		USB2Tag_EPRes_InterfaceNr, unit->unit_USBInterface->IFC_Num, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_AllowShortPackets, TRUE,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

	unit->unit_ECMLink = ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) ||
		( ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM ) && ( ! unit->unit_ECMNotify ) );

	return ( ( ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM ) && ( ! unit->unit_NCMExternal ) ) || ( unit->unit_ECMNotify ) );
}

// --

void
ECM_Free( struct devUnit *unit )
{
	struct USB2IFace *usb2;

	usb2 = unit->unit_IUSB2;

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
		usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, unit->unit_CDCData, 0 );

		if ( unit->unit_MBIMControlAlternate )
		{
			usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, unit->unit_USBInterface, 0 );
		}
	}
}

// --
