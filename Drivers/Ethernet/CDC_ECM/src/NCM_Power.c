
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
SetPower( struct devUnit *unit, U32 operation, U32 flags )
{
	struct USB2_PortPower power;
	struct USB2IFace *usb2;

	U32 previous;

	usb2 = unit->unit_IUSB2;
	previous = unit->unit_NCMPowerState;
	power.Registration = unit->unit_USBRegister;
	power.Operation = operation;
	power.Flags = flags;
	power.State = previous;

	if ( usb2->USB2_Attr_Set( unit->unit_USBInterface->IFC_ID, USB2Tag_Attr_PortPower, &power, sizeof( power ) ) != sizeof( power ) )
	{
		return ( USB2Err_Stack_UnknownCommand );
	}

	unit->unit_NCMPowerState = power.State;

	if ( ( previous & USB2_PORT_POWER_BLOCKED ) && ( ! ( power.State & USB2_PORT_POWER_BLOCKED ) ) )
	{
		SignalSanaEvent( unit, S2EVENT_CONFIGCHANGED );
	}

	return ( power.Result );
}

// --

S32
NCM_PowerCommand( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMPower power;

	S32 error;

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( power ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( &power, request->ios2_Data, sizeof( power ) );

	if ( ( power.Version != USB2_NCM_POWER_VERSION ) || ( power.Operation > USB2_PORT_POWER_RESUME ) ||
		( power.Flags & ~USB2_PORT_POWER_ARM_WAKE ) || ( ( power.Flags ) && ( power.Operation != USB2_PORT_POWER_SUSPEND ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	if ( power.Operation == USB2_PORT_POWER_SUSPEND )
	{
		if ( ( unit->unit_Online ) || ( unit->unit_ControlNeedsSetup ) )
		{
			return ( S2ERR_BAD_STATE );
		}

		CDC_StopNotify( unit );
	}

	error = SetPower( unit, power.Operation, power.Flags );

	power.State = unit->unit_NCMPowerState;
	power.Result = error;

	memcpy( request->ios2_Data, &power, sizeof( power ) );

	if ( ! error )
	{
		if ( power.Operation != USB2_PORT_POWER_STATUS )
		{
			Wired_UpdateLink( unit );
		}

		return ( S2ERR_NO_ERROR );
	}

	if ( error == USB2Err_Device_Detached )
	{
		request->ios2_WireError = S2WERR_UNIT_DISCONNECTED;

		return ( S2ERR_OUTOFSERVICE );
	}

	if ( error == USB2Err_Stack_UnknownCommand )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	return ( error == USB2Err_Device_Nak ? S2ERR_BAD_STATE : S2ERR_SOFTWARE );
}

// --

S32
NCM_PowerPaused( struct devUnit *unit )
{
	struct USB2IFace *usb2;

	U32 state;

	if ( ! ( unit->unit_NCMPowerState & USB2_PORT_POWER_BLOCKED ) )
	{
		return ( FALSE );
	}

	usb2 = unit->unit_IUSB2;

	if ( ( usb2->USB2_Attr_Get( unit->unit_USBRegister->FKT_ID, USB2Tag_Attr_PortPower, &state, sizeof( state ) ) != sizeof( state ) ) ||
		( state & ( USB2_PORT_POWER_BLOCKED | USB2_PORT_POWER_TRANSITION ) ) )
	{
		return ( TRUE );
	}

	unit->unit_NCMPowerState = state;

	SignalSanaEvent( unit, S2EVENT_CONFIGCHANGED );

	return ( FALSE );
}

// --

S32
CDC_PrepareOnline( struct devUnit *unit )
{
	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM )
	{
		if ( unit->unit_NCMPowerState & ( USB2_PORT_POWER_BLOCKED | USB2_PORT_POWER_WAKE_PENDING ) )
		{
			return ( ! SetPower( unit, USB2_PORT_POWER_RESUME, 0 ) );
		}
	}

	return ( MBIM_Reconnect( unit ) );
}

// --
