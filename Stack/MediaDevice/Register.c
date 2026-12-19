
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"

// --

SEC_CODE S32
MediaAudio_ReadPCIEndpoint( struct USB2MediaDevice *base, struct DeviceManagerInterface *backend, U32 version, struct AudioEndpoint *endpoint )
{
	struct USBBase *usbbase;
	struct IOStdReq request;

	usbbase = base->USB;

	MEM_SET( &request, 0, sizeof( request ) );

	request.io_Message.mn_Length = sizeof( request );
	request.io_Command = AUDIO_CMD_ENUM_ENDPOINTS;
	request.io_Flags = IOF_QUICK;
	request.io_Offset = version;
	request.io_Length = sizeof( *endpoint );
	request.io_Data = endpoint;

	backend->BeginIO( (PTR) &request );

	if ( request.io_Error )
	{
		return ( request.io_Error );
	}

	if ( ( request.io_Actual ) && ( request.io_Actual != sizeof( *endpoint ) ) )
	{
		return ( IOERR_BADLENGTH );
	}

	return ( request.io_Actual );
}

// --

SEC_CODE static BOOL
RegisterBackend( struct USB2MediaDevice *base, struct DeviceManagerInterface **slot, struct Device *device )
{
	struct DeviceManagerInterface *manager;
	struct ExecIFace *IExec;
	struct AudioEndpoint endpoint;

	BOOL registered;

	IExec = base->IExec;

	if ( ( ! device ) || ( device == (PTR) base ) )
	{
		return ( FALSE );
	}

	manager = (PTR) IExec->GetInterface( (PTR) device, slot ? "__device" : "main", 1, NULL );

	if ( ! manager )
	{
		return ( FALSE );
	}

	if ( ! slot )
	{
		if ( ( MediaAudio_ReadPCIEndpoint( base, manager, AUDIO_ENDPOINT_VERSION, &endpoint ) != (S32) sizeof( endpoint ) ) ||
			( endpoint.Direction != AUDIO_ENDPOINT_OUTPUT ) || ( ! endpoint.ID[0] ) ||
			( endpoint.LegacyUnit < AUDIO_UNIT_PCI ) || ( endpoint.LegacyUnit >= AUDIO_UNIT_PCI_END ) )
		{
			IExec->DropInterface( (PTR) manager );

			return ( FALSE );
		}

		slot = &base->PCIBackends[endpoint.LegacyUnit - AUDIO_UNIT_PCI];
	}

	IExec->ObtainSemaphore( & base->Lock );

	registered = ! *slot;

	if ( registered )
	{
		*slot = manager;
	}

	IExec->ReleaseSemaphore( & base->Lock );

	if ( ! registered )
	{
		IExec->DropInterface( (PTR) manager );
	}

	return ( registered );
}

// --

SEC_CODE BOOL
MediaDevice_Register( struct USB2MediaIFace *Self, struct Device *device )
{
	struct USB2MediaDevice *base;

	base = (PTR) Self->Data.LibBase;

	return ( RegisterBackend( base, &base->Backend, device ) );
}

// --

SEC_CODE BOOL
MediaDevice_RegisterPCI( struct USB2MediaIFace *Self, struct Device *device )
{
	struct USB2MediaDevice *base;

	base = (PTR) Self->Data.LibBase;

	return ( ( base->Audio ) && ( RegisterBackend( base, NULL, device ) ) );
}

// --

SEC_CODE struct DeviceManagerInterface *
MediaDevice_IOBackend( struct USB2MediaDevice *base, struct IORequest *request )
{
	U32 index;

	for( index = 0; index < AUDIO_PCI_UNIT_COUNT; index++ )
	{
		if ( request->io_Unit == (PTR) &base->PCIBackends[index] )
		{
			return ( base->PCIBackends[index] );
		}
	}

	return ( MediaDevice_Backend( base ) );
}

// --

SEC_CODE struct DeviceManagerInterface *
MediaDevice_PCIBackend( struct USB2MediaDevice *base, U32 index )
{
	struct DeviceManagerInterface *backend;

	base->IExec->ObtainSemaphore( &base->Lock );

	backend = base->PCIBackends[index];

	base->IExec->ReleaseSemaphore( &base->Lock );

	return ( backend );
}

// --

SEC_CODE struct DeviceManagerInterface *
MediaDevice_Backend( struct USB2MediaDevice *base )
{
	struct DeviceManagerInterface *backend;
	struct ExecIFace *IExec;

	IExec = base->IExec;

	IExec->ObtainSemaphore( & base->Lock );

	backend = base->Backend;

	IExec->ReleaseSemaphore( & base->Lock );

	return ( backend );
}

// --
