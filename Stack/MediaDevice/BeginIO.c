
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"
#include <devices/usb2audio.h>
#include "Drivers/Audio/Common/AudioDevice.h"
#include "Drivers/Video/inc/VideoDevice.h"

// --

SEC_CODE void
MediaDevice_BeginIO ( struct DeviceManagerInterface * Self, struct IORequest * request )
{
	struct USB2MediaDevice *		base;
	struct DeviceManagerInterface * backend;

	base = (PTR)Self->Data.LibBase;

	if ( request->io_Command == NSCMD_DEVICEQUERY )
	{
		USB2_DeviceQuery ( (PTR)request, NSDEVTYPE_UNKNOWN, base->Commands );
	}
	else if ( request->io_Message.mn_Length < sizeof ( struct IOStdReq ) )
	{
		request->io_Error = IOERR_BADLENGTH;
	}
	else if ( ( base->Audio ) && ( request->io_Command == AUDIO_CMD_ENUM_ENDPOINTS ) )
	{
		MediaAudio_Enum ( base, (PTR)request );
	}
	else if ( ( base->Audio ) && ( ! request->io_Unit ) && ( request->io_Command == AUDIO_CMD_START_MIXER ) )
	{
		MediaAudio_StartMixer ( base, (PTR)request );
	}
	else if ( ( base->Audio ) && ( ! request->io_Unit )
			  && ( ( request->io_Command == AUDIO_CMD_GET_ENDPOINT_LEVEL )
				   || ( request->io_Command == AUDIO_CMD_SET_ENDPOINT_LEVEL ) ) )
	{
		struct Library * library;

		( (struct IOStdReq *)request )->io_Actual = 0;
		request->io_Error						  = IOERR_NOCMD;

		backend = MediaDevice_Backend ( base );

		if ( backend )
		{
			library = backend->Data.LibBase;

			if ( ( library->lib_Version > AUDIO_DEVICE_VERSION )
				 || ( ( library->lib_Version == AUDIO_DEVICE_VERSION )
					  && ( library->lib_Revision >= AUDIO_ENDPOINT_LEVEL_REVISION ) ) )
			{
				backend->BeginIO ( request );

				return;
			}
		}
	}
	else if ( ( ! base->Audio ) && ( request->io_Command == USB2_CMD_ENUM_UNITS ) )
	{
		struct IOStdReq * io;
		struct Library *  library;

		io			  = (PTR)request;
		io->io_Actual = 0;
		io->io_Error  = IOERR_NOCMD;

		backend = MediaDevice_Backend ( base );

		if ( backend )
		{
			library = backend->Data.LibBase;

			if ( ( library->lib_Version > VIDEO_DEVICE_VERSION )
				 || ( ( library->lib_Version == VIDEO_DEVICE_VERSION )
					  && ( library->lib_Revision >= VIDEO_UNIT_LIST_REVISION ) ) )
			{
				backend->BeginIO ( request );

				return;
			}
		}
		else if ( io->io_Offset == USB2_UNIT_LIST_VERSION )
		{
			io->io_Error = 0;
		}
	}
	else if ( ( base->Audio ) && ( request->io_Unit == (PTR)&base->Bluetooth ) )
	{
		MediaBluetooth_BeginIO ( base, (PTR)request );

		return;
	}
	else if ( request->io_Unit )
	{
		backend = MediaDevice_IOBackend ( base, request );

		backend->BeginIO ( request );

		return;
	}
	else
	{
		( (struct IOStdReq *)request )->io_Actual = 0;
		request->io_Error						  = IOERR_OPENFAIL;
	}

	if ( ! ( request->io_Flags & IOF_QUICK ) )
	{
		base->IExec->ReplyMsg ( (PTR)request );
	}
}

// --
