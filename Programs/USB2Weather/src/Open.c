
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Weather.h"

#include <proto/dos.h>
#include <proto/exec.h>

// --

BOOL
Weather_Open( struct WeatherDevice *device, U32 index )
{
	struct USB2_Interface ifc;

	if ( USB2_Ifc_FindTags( USB2Tag_Find_VendorID, WEATHER_VENDOR, USB2Tag_Find_DeviceID, WEATHER_PRODUCT,
		USB2Tag_Find_Class, USBCLASS_HID, USB2Tag_Find_SubClass, 0, USB2Tag_Find_InterfaceNumber, 0,
		USB2Tag_Find_SeeClaimed, TRUE, USB2Tag_Find_Index, index, USB2Tag_Find_Copy, &ifc, TAG_END ) != &ifc )
	{
		FPrintf( ErrorOutput(), "No 1941:8021 HID weather station at device index %lu.\n", index );

		return ( FALSE );
	}

	device->Reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &ifc.IFC_ID,
		USB2Tag_Reg_Title, "USB2Weather", TAG_END );

	if ( ! device->Reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the weather station interface.\n" );

		return ( FALSE );
	}

	device->In = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, ifc.IFC_Num,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_EndPointNr, 1, USB2Tag_EPRes_BufferSize, WEATHER_BLOCK_SIZE, TAG_END );

	if ( ( ! device->In ) || ( ! device->In->EndPointMax ) ||
		( device->In->BufferSize < WEATHER_BLOCK_SIZE ) || ( ! device->Reg->Res_Control ) )
	{
		FPrintf( ErrorOutput(), "Weather station requires a control endpoint and interrupt endpoint 81.\n" );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

void
Weather_Close( struct WeatherDevice *device )
{
	struct Message *message;

	if ( device->In )
	{
		USB2_EPRes_Release( device->In );
	}

	if ( device->Reg )
	{
		while( ( message = GetMsg( device->Reg->Stack_MsgPort ) ) )
		{
			ReplyMsg( message );
		}

		USB2_Reg_Unregister( device->Reg );
	}
}

// --
