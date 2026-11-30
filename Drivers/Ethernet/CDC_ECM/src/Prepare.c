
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
	U32 length;
	U32 control;
	U32 member;
	U32 segment;
	S32 active;

	control = unit->unit_USBInterface->IFC_Num;
	member = 256;
	segment = 0;
	active = FALSE;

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

			if ( active )
			{
				unit->unit_CDCSubclass = config[6];

				if ( ( config[5] != USBCLASS_CDC_Control ) || ( config[7] == 0xff ) )
				{
					unit->unit_CDCSubclass = CDC_SUBCLASS_RNDIS;
				}
			}
		}
		else if ( ( active ) && ( config[1] == 0x24 ) && ( length >= 3 ) )
		{
			if ( ( config[2] == 6 ) && ( length == 5 ) && ( config[3] == control ) )
			{
				member = config[4];
			}
			else if ( ( config[2] == 0x0f ) && ( length >= 13 ) )
			{
				unit->unit_ECMMAC = config[3];
				segment = CDC_Get16( config + 8 );
			}
			else if ( ( config[2] == 0x1a ) && ( length >= 6 ) )
			{
				unit->unit_NCMCapabilities = config[5];
			}
			else if ( ( config[2] == 0x1b ) && ( length >= 12 ) )
			{
				unit->unit_MBIMControlSize = CDC_Get16( config + 5 );
				unit->unit_MBIMMTU = CDC_Get16( config + 9 );
				unit->unit_MBIMCapabilities = config[11];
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

	if ( ( size ) || ( member >= 256 ) || ( member == control ) ||
		( ( unit->unit_CDCSubclass != CDC_SUBCLASS_RNDIS ) && ( unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM ) &&
		( ( ! unit->unit_ECMMAC ) || ( segment < ETHERNET_MTU ) ) ) )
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

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) && ( ! MBIM_Prepare( unit ) ) )
	{
		return ( FALSE );
	}

	data = usb2->USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, & unit->unit_USBRegister->FKT_ID,
		USB2Tag_Find_Class, USBCLASS_CDC_Data, USB2Tag_Find_InterfaceNumber, member, TAG_END );

	if ( ( ! data ) || ( ! usb2->USB2_Ifc_Claim( unit->unit_USBRegister, data ) ) )
	{
		return ( FALSE );
	}

	if ( ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) || ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM ) ) &&
		( ( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, data, 0 ) ) || ( ! NCM_Configure( unit ) ) ) )
	{
		return ( FALSE );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		unit->unit_CDCReceiveSize = RNDIS_RECEIVE_MAX;
		unit->unit_CDCSendSize = ETHERNET_MTU + RNDIS_HEADER + 1;
	}
	else if ( ! usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, data, 1 ) )
	{
		return ( FALSE );
	}

	*number = member;

	unit->unit_ECMNotify = usb2->USB2_EPRes_ObtainTags( unit->unit_USBRegister,
		USB2Tag_EPRes_InterfaceNr, unit->unit_USBInterface->IFC_Num, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_AllowShortPackets, TRUE,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

	unit->unit_ECMLink = unit->unit_CDCSubclass != CDC_SUBCLASS_MBIM;

	return ( unit->unit_ECMLink || unit->unit_ECMNotify );
}

// --

void
ECM_Free( struct devUnit *unit )
{
	struct USB2IFace *usb2;
	struct USB2_IORequest *io;

	if ( ! unit->unit_ECMNotify )
	{
		return;
	}

	usb2 = unit->unit_IUSB2;
	io = unit->unit_ECMNotify->IORequests[0];

	if ( unit->unit_ECMPending )
	{
		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			IExec->AbortIO( (PTR) io );
		}

		IExec->WaitIO( (PTR) io );

		unit->unit_ECMPending = FALSE;
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
	{
		MBIM_Close( unit );
	}

	usb2->USB2_EPRes_Release( unit->unit_ECMNotify );
}

// --
