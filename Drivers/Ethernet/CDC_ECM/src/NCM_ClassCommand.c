
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

#include <interfaces/usb2ncm.h>

// --

#define NCM_WAKE_SELECTOR 0x0200

S32
NCM_ClassCommand( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMFeatures features;

	U8 data[2];
	U16 interface;
	U16 value;
	S32 error;

	request->ios2_WireError = S2WERR_GENERIC_ERROR;

	if ( ! unit->unit_NCMExtended )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( features ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( & features, request->ios2_Data, sizeof( features ) );

	if ( features.Version != USB2_NCM_FEATURES_VERSION )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	features.WakeSupported = unit->unit_NCMWake & 7;

	if ( features.Operation == USB2_NCM_WAKE_GET_SUPPORTED )
	{
		features.WakeEnabled = 0;
	}
	else
	{
		if ( ( features.Operation > USB2_NCM_WAKE_SET ) ||
			( features.WakeType > USB2_NCM_WAKE_MAGIC_PACKET ) ||
			( ( features.Operation == USB2_NCM_WAKE_SET ) && ( features.WakeEnabled > 1 ) ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		if ( ! ( features.WakeSupported & ( 1U << features.WakeType ) ) )
		{
			return ( S2ERR_NOT_SUPPORTED );
		}

		interface = unit->unit_USBInterface->IFC_Num | NCM_WAKE_SELECTOR;
		value = features.WakeType << 8;

		if ( features.Operation == USB2_NCM_WAKE_GET )
		{
			error = Wired_ControlRequest( unit, 0xa1, NCM_GET_EXTENDED_FEATURE, value, interface, data, sizeof( data ) );

			if ( ! error )
			{
				features.WakeEnabled = CDC_Get16( data );

				if ( features.WakeEnabled > 1 )
				{
					return ( S2ERR_SOFTWARE );
				}
			}
		}
		else
		{
			CDC_Put16( data, features.WakeEnabled );

			error = Wired_ControlRequest( unit, 0x21, NCM_SET_EXTENDED_FEATURE, value, interface, data, sizeof( data ) );
		}

		if ( error == USB2Err_Device_Detached )
		{
			request->ios2_WireError = S2WERR_UNIT_DISCONNECTED;

			return ( S2ERR_OUTOFSERVICE );
		}

		if ( error )
		{
			return ( S2ERR_SOFTWARE );
		}
	}

	memcpy( request->ios2_Data, & features, sizeof( features ) );

	return ( S2ERR_NO_ERROR );
}

// --
