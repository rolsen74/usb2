
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef INTERFACES_USB2MEDIA_H
#define INTERFACES_USB2MEDIA_H

#include <exec/interfaces.h>
#include <exec/io.h>

// Open this unit with an IOStdReq for NSCMD_DEVICEQUERY without hardware.
#define USB2_MEDIA_QUERY_UNIT 0xffffffffUL

#define USB2_MEDIA_INTERFACE "main"
#define USB2_MEDIA_INTERFACE_VERSION 1

struct MsgPort;

// Obtain "main" from an open usb2audio.device or usb2video.device request.
// The registered backend and its manager must remain resident.
struct USB2MediaIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2MediaIFace *Self );
	ULONG APICALL (*Release)( struct USB2MediaIFace *Self );
	void APICALL (*Expunge)( struct USB2MediaIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2MediaIFace *Self );
	BOOL APICALL (*RegisterBackend)( struct USB2MediaIFace *Self, struct Device *backend );

	// Returns NULL on failure. Size is in bytes.
	APTR APICALL (*USB2_IO_AllocBuffer)( struct USB2MediaIFace *Self, ULONG size );
	// Pass the original pointer after all I/O using it has finished.
	void APICALL (*USB2_IO_FreeBuffer)( struct USB2MediaIFace *Self, APTR buffer );

	// The following methods are available on usb2audio.device.
	// Register a PCI playback backend alongside the USB backend.
	BOOL APICALL (*RegisterPCIBackend)( struct USB2MediaIFace *Self, struct Device *backend );
	// Audio level and peak tags from devices/usb2.h.
	ULONG APICALL (*GetAudioAttr)( struct USB2MediaIFace *Self, ULONG unit, ULONG tag, APTR data, ULONG size );
	ULONG APICALL (*SetAudioAttr)( struct USB2MediaIFace *Self, ULONG unit, ULONG tag, APTR data, ULONG size );
	// USB function changes can require a rescan of audio endpoints.
	APTR APICALL (*AddUSBNotify)( struct USB2MediaIFace *Self, struct MsgPort *port );
	void APICALL (*RemoveUSBNotify)( struct USB2MediaIFace *Self, APTR subscription );
};

#endif
