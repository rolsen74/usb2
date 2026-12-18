
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"
#include <devices/usb2audio.h>

// --

static SEC_CODE BOOL
MediaAudio_IsPCIEndpoint( const struct IORequest *request, U32 number )
{
	const struct AudioEndpointRequest *endpoint;

	if ( ( number != AUDIO_UNIT_ENDPOINT ) || ( request->io_Message.mn_Length < sizeof( *endpoint ) ) )
	{
		return ( FALSE );
	}

	endpoint = (PTR) request;

	return ( ( endpoint->Version == AUDIO_ENDPOINT_VERSION ) && ( endpoint->Direction == AUDIO_ENDPOINT_OUTPUT ) &&
		( endpoint->ID[0] == 'p' ) && ( endpoint->ID[1] == 'c' ) &&
		( endpoint->ID[2] == 'i' ) && ( endpoint->ID[3] == '-' ) );
}

// --

SEC_CODE void
MediaDevice_Open( struct DeviceManagerInterface *Self, struct IORequest *request, U32 number, U32 flags )
{
	struct USB2MediaDevice *base;
	struct DeviceManagerInterface *backend;

	struct USB2Prefs prefs;

	U32 first;
	U32 limit;
	U32 index;
	BOOL pciUnit;

	base = (PTR) Self->Data.LibBase;
	request->io_Unit = NULL;
	request->io_Error = IOERR_OPENFAIL;
	pciUnit = ( base->Audio ) && ( number >= AUDIO_UNIT_PCI ) && ( number < AUDIO_UNIT_PCI_END );

	if ( request->io_Message.mn_Length >= sizeof( struct IORequest ) )
	{
		if ( number == USB2_MEDIA_QUERY_UNIT )
		{
			request->io_Error = 0;
		}
		else if ( request->io_Message.mn_Length >= sizeof( struct IOStdReq ) )
		{
			if ( ( base->Audio ) && ( MediaBluetooth_Matches( request, number ) ) )
			{
				MediaBluetooth_Open( base, request );
			}
			else
			{
				backend = NULL;

				// Explicit PCI opens must work while the USB audio driver is blocked.
				if ( ( ! pciUnit ) && ( ( ! base->Audio ) || ( ! MediaAudio_IsPCIEndpoint( request, number ) ) ) )
				{
					backend = MediaDevice_Backend( base );
				}

				if ( backend )
				{
					if ( ( ! base->Audio ) && ( number == USB2_DEFAULT_UNIT ) )
					{
						if ( base->IExec->FindTask( NULL )->tc_Node.ln_Type != NT_PROCESS )
						{
							request->io_Device = NULL;

							return;
						}

						USB2_ReadPrefs( base->USB->usb_IDOS, & prefs );

						number = ( prefs.Units[USB2_DEFAULT_VIDEO] == USB2_UNIT_FIRST ) ? USB2_FIRST_UNIT : (U32) MAX( 0, prefs.Units[USB2_DEFAULT_VIDEO] );
					}

					backend->Open( request, number, flags );
				}

				if ( ( base->Audio ) && ( number == AUDIO_UNIT_FIRST_OUTPUT ) && ( request->io_Error == IOERR_OPENFAIL ) )
				{
					MediaBluetooth_Open( base, request );
				}

				if ( ( base->Audio ) && ( request->io_Error == IOERR_OPENFAIL ) &&
					( ( pciUnit ) || ( number == AUDIO_UNIT_ENDPOINT ) || ( number == AUDIO_UNIT_FIRST_OUTPUT ) ) )
				{
					first = pciUnit ? number - AUDIO_UNIT_PCI : 0;
					limit = pciUnit ? first + 1 : AUDIO_PCI_UNIT_COUNT;

					for( index = first; ( index < limit ) && ( request->io_Error == IOERR_OPENFAIL ); index++ )
					{
						backend = MediaDevice_PCIBackend( base, index );

						if ( backend )
						{
							backend->Open( request, number, flags );

							if ( ! request->io_Error )
							{
								request->io_Unit = (PTR) &base->PCIBackends[index];
							}
						}
					}
				}
			}
		}
	}

	if ( request->io_Error )
	{
		request->io_Device = NULL;

		return;
	}

	if ( base->Audio )
	{
		USB2_GetAHIPlaybackVolume( base->USB, 0 );
	}

	base->IExec->ObtainSemaphore( & base->Lock );

	base->Library.lib_OpenCnt++;
	request->io_Device = (PTR) base;
	request->io_Message.mn_Node.ln_Type = NT_REPLYMSG;

	base->IExec->ReleaseSemaphore( & base->Lock );
}

// --
