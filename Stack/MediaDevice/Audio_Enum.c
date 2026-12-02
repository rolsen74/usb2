
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Bluetooth.h"
#include "Drivers/Audio/inc/AudioDevice.h"

// --

SEC_CODE void
MediaBluetooth_Endpoint( struct USB2MediaDevice *base, const struct BT2AudioOutput *route,
	struct AudioEndpoint *endpoint, BOOL busy )
{
	struct USBBase *usbbase;

	const char id[] = AUDIO_BLUETOOTH_ID;
	const char name[] = "Bluetooth ";
	const char hex[] = "0123456789ABCDEF";
	U32 position;
	U32 byte;

	usbbase = base->USB;
	position = sizeof( name ) - 1;

	MEM_SET( endpoint, 0, sizeof( *endpoint ) );

	endpoint->Direction = AUDIO_ENDPOINT_OUTPUT;
	endpoint->Transport = AUDIO_TRANSPORT_BLUETOOTH;
	endpoint->Flags = AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S16LE ) | ( busy ? AUDIO_ENDPOINT_BUSY : 0 );
	endpoint->LegacyUnit = AUDIO_UNIT_BLUETOOTH;
	endpoint->DefaultFormat.Encoding = AUDIO_ENCODING_PCM_S16LE;
	endpoint->DefaultFormat.SampleRate = MEDIA_BT_RATE;
	endpoint->DefaultFormat.Channels = 2;
	endpoint->DefaultFormat.BitsPerSample = 16;
	endpoint->DefaultFormat.PacketBytes = MEDIA_BT_RATE_ALT * MEDIA_BT_BATCH_US / 1000000U * MEDIA_BT_FRAME_BYTES;
	endpoint->RateCount = 2;
	endpoint->MinimumRate = MEDIA_BT_RATE;
	endpoint->MaximumRate = MEDIA_BT_RATE_ALT;
	endpoint->Rates[0] = MEDIA_BT_RATE;
	endpoint->Rates[1] = MEDIA_BT_RATE_ALT;

	MEM_COPY( (PTR) id, endpoint->ID, sizeof( id ) );

	MEM_COPY( (PTR) name, endpoint->Name, position );

	for ( byte = 0; byte < sizeof( route->Peer ); byte++ )
	{
		if ( byte )
		{
			endpoint->Name[position++] = ':';
		}

		endpoint->Name[position++] = hex[route->Peer[byte] >> 4];
		endpoint->Name[position++] = hex[route->Peer[byte] & 15];
	}
}

// --

SEC_CODE void
MediaAudio_Enum( struct USB2MediaDevice *base, struct IOStdReq *request )
{
	struct DeviceManagerInterface *backend;
	struct DeviceManagerInterface *pci;
	struct Library *library;
	struct BT2AudioOutput route;
	struct AudioEndpoint endpoint;
	struct AudioEndpoint pciEndpoint;
	struct IOStdReq usb;
	struct IOStdReq pciRequest;

	U32 extra;
	U32 bluetoothBytes;
	U32 pciBytes;
	BOOL busy;

	request->io_Actual = 0;
	request->io_Error = IOERR_NOCMD;

	if ( ( request->io_Offset != AUDIO_ENDPOINT_VERSION ) && ( request->io_Offset != AUDIO_ENDPOINT_NATIVE_VERSION ) )
	{
		return;
	}

	base->IExec->ObtainSemaphore( &base->Lock );

	pci = base->PCIBackend;

	base->IExec->ReleaseSemaphore( &base->Lock );

	pciBytes = 0;

	if ( pci )
	{
		base->IExec->CopyMem( request, &pciRequest, sizeof( pciRequest ) );

		pciRequest.io_Flags |= IOF_QUICK;
		pciRequest.io_Length = sizeof( pciEndpoint );
		pciRequest.io_Data = &pciEndpoint;
		pciRequest.io_Error = 0;
		pciRequest.io_Actual = 0;

		pci->BeginIO( (PTR) &pciRequest );

		if ( ( pciRequest.io_Error ) ||
			( ( pciRequest.io_Actual ) && ( pciRequest.io_Actual != sizeof( pciEndpoint ) ) ) )
		{
			request->io_Error = pciRequest.io_Error ? pciRequest.io_Error : IOERR_BADLENGTH;

			return;
		}

		pciBytes = pciRequest.io_Actual;
	}

	bluetoothBytes = MediaBluetooth_Route( base, &route, &busy ) ? sizeof( endpoint ) : 0;
	extra = bluetoothBytes + pciBytes;

	backend = MediaDevice_Backend( base );

	base->IExec->CopyMem( request, &usb, sizeof( usb ) );

	usb.io_Flags |= IOF_QUICK;
	usb.io_Length = request->io_Length >= extra ? request->io_Length - extra : 0;
	usb.io_Error = 0;
	usb.io_Actual = 0;

	if ( backend )
	{
		library = backend->Data.LibBase;

		if ( ( library->lib_Version > AUDIO_DEVICE_VERSION ) ||
			( ( library->lib_Version == AUDIO_DEVICE_VERSION ) && ( library->lib_Revision >= AUDIO_ENDPOINT_BACKEND_REVISION ) ) )
		{
			backend->BeginIO( (PTR) &usb );
		}
		else
		{
			usb.io_Error = IOERR_NOCMD;
		}

		if ( ( extra ) && ( usb.io_Error == IOERR_NOCMD ) )
		{
			usb.io_Actual = 0;
			usb.io_Error = 0;
		}

		if ( ( usb.io_Error ) && ( usb.io_Error != IOERR_BADLENGTH ) )
		{
			request->io_Error = usb.io_Error;

			return;
		}
	}
	else if ( ( ! extra ) && ( request->io_Offset == AUDIO_ENDPOINT_NATIVE_VERSION ) )
	{
		return;
	}

	request->io_Actual = usb.io_Actual + extra;

	if ( ( usb.io_Error ) || ( request->io_Actual > request->io_Length ) ||
		( ( request->io_Actual ) && ( ! request->io_Data ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( bluetoothBytes )
	{
		base->IExec->ObtainSemaphore( &base->Lock );

		busy = ( busy ) || ( base->Bluetooth );

		base->IExec->ReleaseSemaphore( &base->Lock );

		MediaBluetooth_Endpoint( base, &route, &endpoint, busy );

		if ( request->io_Offset == AUDIO_ENDPOINT_VERSION )
		{
			endpoint.Flags &= AUDIO_ENDPOINT_BUSY;
		}

		base->IExec->CopyMem( &endpoint, (U8 *) request->io_Data + usb.io_Actual, bluetoothBytes );
	}

	if ( pciBytes )
	{
		base->IExec->CopyMem( &pciEndpoint, (U8 *) request->io_Data + usb.io_Actual + bluetoothBytes, pciBytes );
	}

	request->io_Error = 0;
}

// --
