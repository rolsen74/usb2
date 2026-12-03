
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
NCM_ExternalDescriptors( const U8 *config, U32 size, U8 interface, U8 *output, U32 capacity, U32 *actual )
{
	U32 length;
	S32 selected;
	S32 found;

	*actual = 0;
	selected = FALSE;
	found = FALSE;

	while( size )
	{
		length = config[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			return ( FALSE );
		}

		if ( config[1] == DSCTYPE_Interface )
		{
			if ( selected )
			{
				break;
			}

			selected = ( length >= 9 ) && ( config[2] == interface ) && ( ! config[3] ) &&
				( config[5] == USBCLASS_CDC_Control ) && ( config[6] == CDC_SUBCLASS_NCM ) &&
				( config[7] == 0xfe );
		}
		else if ( ( selected ) && ( config[1] == 0x24 ) && ( length >= 3 ) &&
			( ( config[2] == 0x16 ) || ( config[2] == 0x17 ) ) )
		{
			if ( config[2] == 0x16 )
			{
				if ( ( found ) || ( length != 22 ) )
				{
					return ( FALSE );
				}

				found = TRUE;
			}
			else if ( ( ! found ) || ( length < 4 ) )
			{
				return ( FALSE );
			}

			if ( ( output ) && ( *actual + length <= capacity ) )
			{
				memcpy( output + *actual, config, length );
			}

			*actual += length;
		}

		config += length;
		size -= length;
	}

	return ( found );
}

// --

static S32
Describe( struct devUnit *unit, struct USB2NCMExternal *command )
{
	struct USB2IFace *usb2;

	U8 *config;
	U32 size;
	U32 actual;
	S32 ok;

	usb2 = unit->unit_IUSB2;

	if ( ( usb2->USB2_Attr_Get( unit->unit_USBRegister->FKT_ID, USB2Tag_Attr_ConfigSize,
		&size, sizeof( size ) ) != sizeof( size ) ) || ( size < 9 ) || ( size > 65535 ) )
	{
		return ( S2ERR_OUTOFSERVICE );
	}

	actual = 0;

	config = IExec->AllocVecTags( size, TAG_END );

	if ( ! config )
	{
		return ( S2ERR_NO_RESOURCES );
	}

	ok = ( usb2->USB2_Attr_Get( unit->unit_USBRegister->FKT_ID, USB2Tag_Attr_ConfigDesc, config, size ) == size ) &&
		NCM_ExternalDescriptors( config, size, unit->unit_USBInterface->IFC_Num, NULL, 0, &actual );

	if ( ( ok ) && ( command->Buffer ) && ( command->Length >= actual ) )
	{
		NCM_ExternalDescriptors( config, size, unit->unit_USBInterface->IFC_Num,
			command->Buffer, command->Length, &actual );
	}

	command->Actual = actual;

	IExec->FreeVec( config );

	if ( ! ok )
	{
		return ( S2ERR_OUTOFSERVICE );
	}

	return ( command->Length < command->Actual ? S2ERR_MTU_EXCEEDED : S2ERR_NO_ERROR );
}

// --

S32
NCM_ExternalCommand( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMExternal command;

	U8 *data;
	U16 interface;
	U32 actual;
	S32 error;

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( command ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( &command, request->ios2_Data, sizeof( command ) );

	if ( ( command.Version != USB2_NCM_EXTERNAL_VERSION ) || ( command.Operation > USB2_NCM_EXTERNAL_RECEIVE ) ||
		( ( command.Length ) && ( ! command.Buffer ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	command.Actual = 0;
	command.ResponseCount = unit->unit_NCMResponseCount;
	error = S2ERR_NO_ERROR;

	if ( command.Operation == USB2_NCM_EXTERNAL_DESCRIPTORS )
	{
		error = Describe( unit, &command );
	}
	else if ( command.Operation != USB2_NCM_EXTERNAL_STATUS )
	{
		if ( ( ! command.Length ) || ( command.Length > 65535 ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		if ( ! ( unit->unit_NCMCapabilities & 4 ) )
		{
			return ( S2ERR_NOT_SUPPORTED );
		}

		if ( ( unit->unit_CDCPowerState & USB2_PORT_POWER_BLOCKED ) ||
			( ! NCM_IsRXOwner( unit, request ) ) )
		{
			return ( S2ERR_BAD_STATE );
		}

		data = IExec->AllocVecTags( command.Length, TAG_END );

		if ( ! data )
		{
			return ( S2ERR_NO_RESOURCES );
		}

		interface = unit->unit_USBInterface->IFC_Num;

		if ( command.Operation == USB2_NCM_EXTERNAL_SEND )
		{
			memcpy( data, command.Buffer, command.Length );

			error = Wired_ControlRequest( unit, 0x21, 0x00, 0, interface, data, command.Length );

			if ( ! error )
			{
				command.Actual = command.Length;
			}
		}
		else
		{
			error = Wired_ControlRead( unit, 0x01, 0, interface, data, command.Length, &actual );

			if ( ! error )
			{
				command.Actual = actual;

				memcpy( command.Buffer, data, actual );
			}
		}

		IExec->FreeVec( data );

		if ( error == USB2Err_Device_Detached )
		{
			request->ios2_WireError = S2WERR_UNIT_DISCONNECTED;
			error = S2ERR_OUTOFSERVICE;
		}
		else if ( error )
		{
			error = S2ERR_SOFTWARE;
		}
	}

	memcpy( request->ios2_Data, &command, sizeof( command ) );

	return ( error );
}

// --
