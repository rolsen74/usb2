
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

#define TMC_INTERFACE_CAPS_OFFSET 4
#define TMC_DEVICE_CAPS_OFFSET 5
#define TMC488_VERSION_OFFSET 12
#define TMC488_INTERFACE_CAPS_OFFSET 14
#define TMC488_DEVICE_CAPS_OFFSET 15

// --

static BOOL
TMC_GetCapabilities( struct TMCDevice *device )
{
	U8 capabilities[24];
	S32 status;

	status = TMC_Control( device, TMC_INTERFACE, TMC_GET_CAPABILITIES, 0, device->Interface,
		capabilities, sizeof( capabilities ), TMC_TIMEOUT );

	if ( status != TMC_STATUS_SUCCESS )
	{
		FPrintf( ErrorOutput(), "USBTMC GET_CAPABILITIES failed (status %ld).\n", status );

		return ( FALSE );
	}

	device->InterfaceCaps = capabilities[TMC_INTERFACE_CAPS_OFFSET];
	device->DeviceCaps = capabilities[TMC_DEVICE_CAPS_OFFSET];

	if ( device->Protocol == TMC_USB488_PROTOCOL )
	{
		device->USB488Version = capabilities[TMC488_VERSION_OFFSET] |
			( (U16) capabilities[TMC488_VERSION_OFFSET + 1] << 8 );
		device->USB488InterfaceCaps = capabilities[TMC488_INTERFACE_CAPS_OFFSET];
		device->USB488DeviceCaps = capabilities[TMC488_DEVICE_CAPS_OFFSET];
	}

	return ( TRUE );
}

// --

BOOL
TMC_Open( struct TMCDevice *device, struct TMCTarget *target )
{
	device->Interface = target->Interface.IFC_Num;
	device->InAddress = target->InAddress;
	device->OutAddress = target->OutAddress;
	device->InterruptAddress = target->InterruptAddress;
	device->Protocol = target->Protocol;
	device->InterfaceID = target->Interface.IFC_ID;

	device->Reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &target->Interface.IFC_ID,
		USB2Tag_Reg_Title, "USB2TMC instrument", TAG_END );

	if ( ! device->Reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the instrument interface.\n" );

		return ( FALSE );
	}

	if ( ! USB2_Ifc_SetAlt( device->Reg, &target->Interface, 0 ) )
	{
		FPrintf( ErrorOutput(), "Could not select USBTMC alternate setting zero.\n" );

		return ( FALSE );
	}

	device->In = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, (U32) device->Interface,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EndPointNr, (U32) device->InAddress,
		USB2Tag_EPRes_BufferSize, TMC_BUFFER, TAG_END );

	device->Out = USB2_EPRes_ObtainTags( device->Reg, USB2Tag_EPRes_InterfaceNr, (U32) device->Interface,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EndPointNr, (U32) device->OutAddress,
		USB2Tag_EPRes_BufferSize, TMC_BUFFER, TAG_END );

	if ( ( ! device->In ) || ( ! device->Out ) ||
		( device->In->EndPointMax < TMC_HEADER ) || ( device->In->EndPointMax > TMC_BUFFER / 2 ) )
	{
		FPrintf( ErrorOutput(), "Could not obtain valid USBTMC bulk endpoints.\n" );

		return ( FALSE );
	}

	return ( TMC_GetCapabilities( device ) );
}

// --

void
TMC_Close( struct TMCDevice *device )
{
	struct Message *message;

	if ( device->In )
	{
		USB2_EPRes_Release( device->In );
	}

	if ( device->Out )
	{
		USB2_EPRes_Release( device->Out );
	}

	if ( device->Interrupt )
	{
		USB2_EPRes_Release( device->Interrupt );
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
