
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
#define USB2_MEDIA_IOBUFFER_INTERFACE "io-buffer"
#define USB2_MEDIA_IOBUFFER_INTERFACE_VERSION 1
#define USB2_AUDIO_CONTROL_INTERFACE "audio-control"
#define USB2_AUDIO_CONTROL_INTERFACE_VERSION 1

// Same interface layout. Registers one playback endpoint alongside the USB backend.
// The PCI backend accepts its reserved unit, AUDIO_UNIT_FIRST_OUTPUT and a
// matching AUDIO_UNIT_ENDPOINT request by ID and direction. Registration reads
// one AudioEndpoint to determine the backend's reserved LegacyUnit. An unmatched or unavailable
// endpoint returns IOERR_OPENFAIL. An open endpoint returns IOERR_UNITBUSY.
// AUDIO_CMD_ENUM_ENDPOINTS completes synchronously with one AudioEndpoint when
// available, or zero bytes when unavailable.
#define USB2_MEDIA_PCI_AUDIO_INTERFACE "pci-audio"
// The same interface layout on stacks with multiple PCI playback slots.
#define USB2_MEDIA_PCI_AUDIO_MULTI_INTERFACE "pci-audio-multi"

// Obtain "main" on usb2audio.device or usb2video.device, opened on the query unit.
// The registered backend and its manager must remain resident.
struct USB2MediaIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2MediaIFace *Self );
	ULONG APICALL (*Release)( struct USB2MediaIFace *Self );
	void APICALL (*Expunge)( struct USB2MediaIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2MediaIFace *Self );
	BOOL APICALL (*RegisterBackend)( struct USB2MediaIFace *Self, struct Device *backend );
};

// Obtain from an open usb2audio.device or usb2video.device request.
struct USB2MediaIOBufferIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2MediaIOBufferIFace *Self );
	ULONG APICALL (*Release)( struct USB2MediaIOBufferIFace *Self );
	void APICALL (*Expunge)( struct USB2MediaIOBufferIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2MediaIOBufferIFace *Self );
	// Returns NULL on failure. Size is in bytes.
	APTR APICALL (*USB2_IO_AllocBuffer)( struct USB2MediaIOBufferIFace *Self, ULONG size );
	// Pass the original pointer after all I/O using it has finished.
	void APICALL (*USB2_IO_FreeBuffer)( struct USB2MediaIOBufferIFace *Self, APTR buffer );
};

struct MsgPort;

// Obtain from usb2audio.device on USB2_MEDIA_QUERY_UNIT.
struct USB2AudioControlIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct USB2AudioControlIFace *Self );
	ULONG APICALL (*Release)( struct USB2AudioControlIFace *Self );
	void APICALL (*Expunge)( struct USB2AudioControlIFace *Self );
	struct Interface *APICALL (*Clone)( struct USB2AudioControlIFace *Self );
	// Audio level and peak tags from devices/usb2.h.
	ULONG APICALL (*GetAudioAttr)( struct USB2AudioControlIFace *Self, ULONG unit, ULONG tag, APTR data, ULONG size );
	ULONG APICALL (*SetAudioAttr)( struct USB2AudioControlIFace *Self, ULONG unit, ULONG tag, APTR data, ULONG size );
	// USB function changes can require a rescan of audio endpoints.
	APTR APICALL (*AddUSBNotify)( struct USB2AudioControlIFace *Self, struct MsgPort *port );
	void APICALL (*RemoveUSBNotify)( struct USB2AudioControlIFace *Self, APTR subscription );
};

#endif
