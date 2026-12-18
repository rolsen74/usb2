
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef STACK_MEDIADEVICE_H
#define STACK_MEDIADEVICE_H

#include "usb2_all.h"
#include <devices/usb2defaults.h>
#include <devices/usb2audio.h>
#include <interfaces/usb2media.h>

struct MediaBluetooth;

struct USB2MediaDevice
{
	struct Library					Library;
	struct USBBase *				USB;
	struct ExecIFace *				IExec;
	struct SignalSemaphore			Lock;
	struct DeviceManagerInterface * Backend;
	struct DeviceManagerInterface * PCIBackends[AUDIO_PCI_UNIT_COUNT];
	struct MediaBluetooth *			Bluetooth;
	const U16 *						Commands;
	BOOL							Audio;
	BOOL							MixerRunning;
};

// --

SEC_CODE S32  MediaDevice_Create ( struct USBBase * usbbase );
SEC_CODE BOOL MediaDevice_Register ( struct USB2MediaIFace * Self, struct Device * backend );
SEC_CODE BOOL MediaDevice_RegisterPCI ( struct USB2MediaIFace * Self, struct Device * backend );
SEC_CODE PTR  MediaDevice_IO_AllocBuffer ( struct USB2MediaIOBufferIFace * Self, U32 size );
SEC_CODE void MediaDevice_IO_FreeBuffer ( struct USB2MediaIOBufferIFace * Self, PTR buffer );
SEC_CODE U32  MediaAudio_GetAttr ( struct USB2AudioControlIFace * Self, U32 unit, U32 tag, PTR data, U32 size );
SEC_CODE U32  MediaAudio_SetAttr ( struct USB2AudioControlIFace * Self, U32 unit, U32 tag, PTR data, U32 size );
SEC_CODE PTR  MediaAudio_AddUSBNotify ( struct USB2AudioControlIFace * Self, struct MsgPort * port );
SEC_CODE void MediaAudio_RemoveUSBNotify ( struct USB2AudioControlIFace * Self, PTR subscription );
SEC_CODE struct DeviceManagerInterface * MediaDevice_IOBackend ( struct USB2MediaDevice * base, struct IORequest * request );
SEC_CODE struct DeviceManagerInterface * MediaDevice_PCIBackend ( struct USB2MediaDevice * base, U32 index );
SEC_CODE S32 MediaAudio_ReadPCIEndpoint ( struct USB2MediaDevice * base, struct DeviceManagerInterface * backend, U32 version,
										  struct AudioEndpoint * endpoint );
SEC_CODE struct DeviceManagerInterface * MediaDevice_Backend ( struct USB2MediaDevice * base );
SEC_CODE void MediaDevice_Open ( struct DeviceManagerInterface * Self, struct IORequest * request, U32 number, U32 flags );
SEC_CODE PTR  MediaDevice_Close ( struct DeviceManagerInterface * Self, struct IORequest * request );
SEC_CODE void MediaDevice_BeginIO ( struct DeviceManagerInterface * Self, struct IORequest * request );
SEC_CODE void MediaDevice_AbortIO ( struct DeviceManagerInterface * Self, struct IORequest * request );

SEC_CODE BOOL MediaBluetooth_Matches ( struct IORequest * request, U32 unit );
SEC_CODE void MediaBluetooth_Open ( struct USB2MediaDevice * base, struct IORequest * request );
SEC_CODE void MediaBluetooth_Close ( struct USB2MediaDevice * base, struct IORequest * request );
SEC_CODE void MediaBluetooth_BeginIO ( struct USB2MediaDevice * base, struct IOStdReq * request );
SEC_CODE void MediaBluetooth_AbortIO ( struct USB2MediaDevice * base, struct IOStdReq * request );
SEC_CODE void MediaAudio_Enum ( struct USB2MediaDevice * base, struct IOStdReq * request );
SEC_CODE void MediaAudio_StartMixer ( struct USB2MediaDevice * base, struct IOStdReq * request );
SEC_CODE void MediaAudio_BootMixer ( struct USBBase * usbbase );

#endif
