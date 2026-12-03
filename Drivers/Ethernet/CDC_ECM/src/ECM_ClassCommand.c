
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

#include <interfaces/usb2ecm.h>

// --

static S32
PowerFilter( struct devUnit *unit, struct USB2ECMControl *control, struct IOSana2Req *request )
{
	U8 data[2 + ( ETHERNET_MTU + 7 ) / 8 + ETHERNET_MTU];
	U32 last;
	U8 mask;
	U16 length;
	U16 interface;
	S32 error;

	if ( control->Selector >= unit->unit_ECMPowerFilters )
	{
		return ( unit->unit_ECMPowerFilters ? S2ERR_BAD_ARGUMENT : S2ERR_NOT_SUPPORTED );
	}

	length = 0;
	interface = unit->unit_USBInterface->IFC_Num;

	if ( control->Operation == USB2_ECM_SET_POWER_FILTER )
	{
		if ( ( ! control->PatternLength ) || ( control->PatternLength > ETHERNET_MTU ) ||
			( control->MaskLength != ( control->PatternLength + 7 ) / 8 ) ||
			( ! control->Mask ) || ( ! control->Pattern ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		last = ( control->PatternLength - 1 ) & 7;
		mask = control->Mask[control->MaskLength - 1];

		if ( ( mask >> last ) != 1 )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		CDC_Put16( data, control->MaskLength );

		memcpy( data + 2, control->Mask, control->MaskLength );

		memcpy( data + 2 + control->MaskLength, control->Pattern, control->PatternLength );

		length = 2 + control->MaskLength + control->PatternLength;
	}

	error = 0;

	if ( control->Operation != USB2_ECM_GET_POWER_FILTER )
	{
		error = Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
			0x41, control->Selector, interface, length ? data : NULL, length );
	}

	if ( ! error )
	{
		error = Wired_ControlRequest( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0x42, control->Selector, interface, data, 2 );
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

	control->Value = CDC_Get16( data );

	return ( control->Value <= 1 ? S2ERR_NO_ERROR : S2ERR_SOFTWARE );
}

// --

S32
ECM_ClassCommand( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2ECMControl control;

	U32 value;
	S32 error;

	request->ios2_WireError = S2WERR_GENERIC_ERROR;

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( control ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( & control, request->ios2_Data, sizeof( control ) );

	if ( control.Version != USB2_ECM_CONTROL_VERSION )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	control.Statistics = unit->unit_ECMStatistics;
	control.MulticastFilters = unit->unit_ECMMulticastFilters;
	control.PowerFilters = unit->unit_NCMExtended ? 0 : unit->unit_ECMPowerFilters;
	control.Value = 0;

	switch( control.Operation )
	{
		case USB2_ECM_GET_CAPABILITIES:
		{
			break;
		}

		case USB2_ECM_GET_STATISTIC:
		{
			if ( ( ! control.Selector ) || ( control.Selector > 0x1d ) )
			{
				return ( S2ERR_BAD_ARGUMENT );
			}

			error = ECM_ReadStatistic( unit, control.Selector, & value );

			if ( error == IOERR_NOCMD )
			{
				return ( S2ERR_NOT_SUPPORTED );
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

			control.Value = value;

			break;
		}

		case USB2_ECM_GET_POWER_FILTER:
		case USB2_ECM_SET_POWER_FILTER:
		case USB2_ECM_CLEAR_POWER_FILTER:
		{
			if ( ! control.PowerFilters )
			{
				return ( S2ERR_NOT_SUPPORTED );
			}

			error = PowerFilter( unit, & control, request );

			if ( error )
			{
				return ( error );
			}

			break;
		}

		default:
		{
			return ( S2ERR_BAD_ARGUMENT );
		}
	}

	memcpy( request->ios2_Data, & control, sizeof( control ) );

	return ( S2ERR_NO_ERROR );
}

// --
