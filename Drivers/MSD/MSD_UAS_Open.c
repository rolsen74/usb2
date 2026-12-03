
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "MSD.h"

// --

#ifdef MSD_UAS

static S32
FindPipes( const U8 *config, U32 size, U32 number, U8 *alternate, U8 *pipes )
{
	U32 length;
	U32 count;
	U32 pipe;
	U32 seen;
	U32 bit;
	U8 endpoint;
	S32 active;

	count = 0;
	seen = 0;
	endpoint = 0;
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
			if ( count == 4 )
			{
				return ( TRUE );
			}

			pipes[0] = 0;
			pipes[1] = 0;
			pipes[2] = 0;
			pipes[3] = 0;
			count = 0;
			seen = 0;
			endpoint = 0;
			active = ( ( length >= 9 ) && ( config[2] == number ) && ( config[5] == USBCLASS_Mass_Storage ) &&
				( config[6] == MSD_SubClass_SCSI ) && ( config[7] == MSD_Protocol_UAS ) );

			if ( active )
			{
				*alternate = config[3];
			}
		}
		else if ( ( active ) && ( config[1] == DSCTYPE_EndPoint ) )
		{
			endpoint = 0;

			if ( ( length >= 7 ) && ( ( config[3] & EPATT_Type_Mask ) == EPATT_Type_Bulk ) &&
				( EPADR_Dir_Number( config[2] ) ) && ( ! ( config[2] & 0x70 ) ) )
			{
				endpoint = config[2];
			}
		}
		else if ( ( active ) && ( config[1] == 0x24 ) && ( length == 4 ) && ( endpoint ) )
		{
			pipe = config[2];
			bit = 1U << ( EPADR_Dir_Number( endpoint ) + ( ( endpoint & EPADR_Dir_In ) ? 16 : 0 ) );

			if ( ( pipe < 1 ) || ( pipe > 4 ) || ( pipes[pipe - 1] ) ||
				( seen & bit ) ||
				( ( ( endpoint & EPADR_Dir_Mask ) != 0 ) != ( ( pipe == 2 ) || ( pipe == 3 ) ) ) )
			{
				return ( FALSE );
			}

			pipes[pipe - 1] = endpoint;
			seen |= bit;
			endpoint = 0;
			count++;
		}

		config += length;
		size -= length;
	}

	return ( ( ! size ) && ( count == 4 ) );
}

// --

SEC_CODE S32
MSD_UAS_Open( struct USBBase *usbbase, struct MSDDevice *msddev, struct USB2_DriverMessage *msg )
{
	struct RealRegister *reg;
	struct USB2IFace *usb2;

	U8 alternate;
	U8 pipes[4];

	reg = msddev->msddev_Register;
	usb2 = msg->IUSB2;
	alternate = 0;

	if ( ( reg->reg_Function->fkt_Speed != USBSPEED_High ) ||
		( ! FindPipes( (PTR) msg->ConfigDescriptors, reg->reg_Function->fkt_Config_Desc_Size,
			msddev->msddev_InterfaceNr, & alternate, pipes ) ) )
	{
		return ( 0 );
	}

	if ( ! usb2->USB2_Ifc_SetAlt( & reg->reg_Public, msg->Interface, alternate ) )
	{
		return ( -1 );
	}

	msddev->msddev_UASCommand = ENDPOINTRES_OBTAINTAGS( reg, USB2Tag_EPRes_InterfaceNr, msddev->msddev_InterfaceNr,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EndPointNr, pipes[0], TAG_END );

	msddev->msddev_UASStatus = ENDPOINTRES_OBTAINTAGS( reg, USB2Tag_EPRes_InterfaceNr, msddev->msddev_InterfaceNr,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EndPointNr, pipes[1],
		USB2Tag_EPRes_AllowShortPackets, TRUE, TAG_END );

	msddev->msddev_Res_Bulk_In = ENDPOINTRES_OBTAINTAGS( reg, USB2Tag_EPRes_InterfaceNr, msddev->msddev_InterfaceNr,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EndPointNr, pipes[2],
		USB2Tag_EPRes_AllowShortPackets, TRUE, TAG_END );

	msddev->msddev_Res_Bulk_Out = ENDPOINTRES_OBTAINTAGS( reg, USB2Tag_EPRes_InterfaceNr, msddev->msddev_InterfaceNr,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EndPointNr, pipes[3], TAG_END );

	if ( ( ! msddev->msddev_UASCommand ) || ( ! msddev->msddev_UASStatus ) ||
		( ! msddev->msddev_Res_Bulk_In ) || ( ! msddev->msddev_Res_Bulk_Out ) )
	{
		return ( -1 );
	}

	return ( 1 );
}


#endif

// --
