
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"
#include "Drivers/Audio/Common/AudioDevice.h"
#include "Drivers/Video/inc/VideoDevice.h"

// --

SEC_RODATA static const U16 AudioCommands[] = { NSCMD_DEVICEQUERY,
												CMD_READ,
												CMD_WRITE,
												CMD_RESET,
												AUDIO_CMD_QUERY,
												AUDIO_CMD_SET_RATE,
												AUDIO_CMD_GET_GAIN,
												AUDIO_CMD_SET_GAIN,
												AUDIO_CMD_CHECK_RATE,
												AUDIO_CMD_QUEUE_WRITE,
												AUDIO_CMD_ENUM_ENDPOINTS,
												AUDIO_CMD_READ_TIMED,
												AUDIO_CMD_GET_PLAYBACK_INFO,
												AUDIO_CMD_QUERY_ENDPOINT,
												AUDIO_CMD_SET_ENCODING,
												AUDIO_CMD_GET_CLOCK_VALIDITY,
												AUDIO_CMD_GET_MUTE,
												AUDIO_CMD_SET_MUTE,
												AUDIO_CMD_GET_GAIN_RANGES,
												AUDIO_CMD_GET_CLOCK_RATE,
												AUDIO_CMD_GET_CHANNEL_MUTE,
												AUDIO_CMD_GET_CHANNEL_GAIN,
												AUDIO_CMD_SET_CHANNEL_MUTE,
												AUDIO_CMD_SET_CHANNEL_GAIN,
												AUDIO_CMD_GET_CHANNEL_GAIN_RANGES,
												AUDIO_CMD_GET_AUTOMATIC_GAIN,
												AUDIO_CMD_SET_AUTOMATIC_GAIN,
												AUDIO_CMD_GET_INPUT_GAIN,
												AUDIO_CMD_SET_INPUT_GAIN,
												AUDIO_CMD_GET_INPUT_GAIN_RANGES,
												AUDIO_CMD_GET_CHANNEL_LAYOUT,
												AUDIO_CMD_GET_CLOCK_SELECTOR,
												AUDIO_CMD_SET_CLOCK_SELECTOR,
												AUDIO_CMD_SET_UAC4_COMMIT_GROUP,
												AUDIO_CMD_SET_UAC4_FEATURE_BATCH,
												AUDIO_CMD_GET_USB_FORMAT,
												AUDIO_CMD_SET_USB_FORMAT,
												AUDIO_CMD_USB_PACKETS,
												AUDIO_CMD_WAIT_CLOCK_EVENT,
												AUDIO_CMD_GET_ENDPOINT_LEVEL,
												AUDIO_CMD_SET_ENDPOINT_LEVEL,
												AUDIO_CMD_START_MIXER,
												0 };

SEC_RODATA static const U16 VideoCommands[] = { NSCMD_DEVICEQUERY,
												USB2_CMD_ENUM_UNITS,
												CMD_READ,
												VIDEO_CMD_QUERY,
												VIDEO_CMD_GET_MODE,
												VIDEO_CMD_SET_MODE,
												VIDEO_CMD_STOP,
												VIDEO_CMD_GET_ISO_BUFFER_SIZE,
												VIDEO_CMD_SET_ISO_BUFFERS,
												VIDEO_CMD_GET_CAPTURE_STATS,
												VIDEO_CMD_GET_BRIGHTNESS,
												VIDEO_CMD_GET_CONTRAST,
												VIDEO_CMD_GET_GAIN,
												VIDEO_CMD_GET_SATURATION,
												VIDEO_CMD_GET_SHARPNESS,
												VIDEO_CMD_GET_FRAME_INFO,
												VIDEO_CMD_GET_STREAM_ERROR,
												VIDEO_CMD_VC_CONTROL,
												VIDEO_CMD_READ_STATUS,
												VIDEO_CMD_SET_INTERVAL,
												VIDEO_CMD_GET_FORMAT_CHANGE,
												VIDEO_CMD_PREPARE_STILL,
												VIDEO_CMD_TRIGGER_STILL,
												0 };

// --

SEC_CODE static U32
Obtain ( struct Interface * Self )
{
	return ( ++Self->Data.RefCount );
}

// --

SEC_CODE static U32
Release ( struct Interface * Self )
{
	return ( --Self->Data.RefCount );
}

// --

SEC_CODE static PTR
Expunge ( struct DeviceManagerInterface * Self UNUSED )
{
	return ( NULL );
}

// --

SEC_RODATA static const PTR ManagerVectors[] = { (PTR)Obtain,
												 (PTR)Release,
												 NULL,
												 NULL,
												 (PTR)MediaDevice_Open,
												 (PTR)MediaDevice_Close,
												 (PTR)Expunge,
												 NULL,
												 (PTR)MediaDevice_BeginIO,
												 (PTR)MediaDevice_AbortIO,
												 (PTR)-1 };

SEC_RODATA static const struct TagItem ManagerTags[]
	= { { MIT_Name, ( Tag ) "__device" }, { MIT_VectorTable, (Tag)ManagerVectors }, { MIT_Version, 1 }, { TAG_END, 0 } };

SEC_RODATA static const PTR MainVectors[] = { (PTR)Obtain, (PTR)Release, NULL, NULL, (PTR)MediaDevice_Register, (PTR)-1 };

SEC_RODATA static const struct TagItem MainTags[] = { { MIT_Name, (Tag)USB2_MEDIA_INTERFACE },
													  { MIT_VectorTable, (Tag)MainVectors },
													  { MIT_Version, USB2_MEDIA_INTERFACE_VERSION },
													  { TAG_END, 0 } };

SEC_RODATA static const PTR PCIVectors[] = { (PTR)Obtain, (PTR)Release, NULL, NULL, (PTR)MediaDevice_RegisterPCI, (PTR)-1 };

SEC_RODATA static const struct TagItem PCITags[] = { { MIT_Name, (Tag)USB2_MEDIA_PCI_AUDIO_INTERFACE },
													 { MIT_VectorTable, (Tag)PCIVectors },
													 { MIT_Version, USB2_MEDIA_INTERFACE_VERSION },
													 { TAG_END, 0 } };

SEC_RODATA static const struct TagItem PCIMultiTags[] =
	{ { MIT_Name, (Tag)USB2_MEDIA_PCI_AUDIO_MULTI_INTERFACE }, { MIT_VectorTable, (Tag)PCIVectors },
		{ MIT_Version, USB2_MEDIA_INTERFACE_VERSION }, { TAG_END, 0 } };

SEC_RODATA static const PTR IOBufferVectors[] = { (PTR)Obtain, (PTR)Release, NULL, NULL,
	(PTR)MediaDevice_IO_AllocBuffer, (PTR)MediaDevice_IO_FreeBuffer, (PTR)-1 };

SEC_RODATA static const struct TagItem IOBufferTags[] =
	{ { MIT_Name, (Tag)USB2_MEDIA_IOBUFFER_INTERFACE }, { MIT_VectorTable, (Tag)IOBufferVectors },
		{ MIT_Version, USB2_MEDIA_IOBUFFER_INTERFACE_VERSION }, { TAG_END, 0 } };

SEC_RODATA static const PTR AudioControlVectors[] = { (PTR)Obtain, (PTR)Release, NULL, NULL,
	(PTR)MediaAudio_GetAttr, (PTR)MediaAudio_SetAttr, (PTR)MediaAudio_AddUSBNotify,
	(PTR)MediaAudio_RemoveUSBNotify, (PTR)-1 };

SEC_RODATA static const struct TagItem AudioControlTags[] =
	{ { MIT_Name, (Tag)USB2_AUDIO_CONTROL_INTERFACE }, { MIT_VectorTable, (Tag)AudioControlVectors },
		{ MIT_Version, USB2_AUDIO_CONTROL_INTERFACE_VERSION }, { TAG_END, 0 } };

SEC_RODATA static const PTR AudioInterfaces[] =
	{ (PTR)ManagerTags, (PTR)MainTags, (PTR)PCITags, (PTR)PCIMultiTags, (PTR)IOBufferTags, (PTR)AudioControlTags, NULL };

SEC_RODATA static const PTR Interfaces[] = { (PTR)ManagerTags, (PTR)MainTags, (PTR)IOBufferTags, NULL };

// --

SEC_CODE static struct USB2MediaDevice *
Alloc ( struct USBBase * usbbase, STR name, STR id, U16 version, U16 revision, const U16 * commands )
{
	struct USB2MediaDevice * base;
	struct ExecIFace *		 IExec;

	IExec = usbbase->usb_IExec;

	base = (PTR)IExec->CreateLibraryTags ( CLT_NoLegacyIFace, TRUE, CLT_Interfaces,
		( commands == AudioCommands ) ? AudioInterfaces : Interfaces, CLT_DataSize, sizeof ( *base ),
										   TAG_END );

	if ( ! base )
	{
		return ( NULL );
	}

	base->Library.lib_Node.ln_Type = NT_DEVICE;
	base->Library.lib_Node.ln_Name = name;
	base->Library.lib_Flags		   = LIBF_SUMUSED | LIBF_CHANGED;
	base->Library.lib_Version	   = version;
	base->Library.lib_Revision	   = revision;
	base->Library.lib_IdString	   = id;
	base->USB					   = usbbase;
	base->IExec					   = IExec;
	base->Commands				   = commands;
	base->Audio					   = ( commands == AudioCommands );

	IExec->InitSemaphore ( &base->Lock );

	return ( base );
}

// --

SEC_CODE S32
MediaDevice_Create ( struct USBBase * usbbase )
{
	struct USB2MediaDevice * audio;
	struct USB2MediaDevice * video;
	struct ExecIFace *		 IExec;

	IExec = usbbase->usb_IExec;

	audio = Alloc ( usbbase, AUDIO_DEVICE_NAME, AUDIO_DEVICE_ID, AUDIO_DEVICE_VERSION, AUDIO_DEVICE_REVISION, AudioCommands );

	if ( ! audio )
	{
		return ( FALSE );
	}

	video = Alloc ( usbbase, VIDEO_DEVICE_NAME, VIDEO_DEVICE_ID, VIDEO_DEVICE_VERSION, VIDEO_DEVICE_REVISION, VideoCommands );

	if ( ! video )
	{
		IExec->DeleteLibrary ( (PTR)audio );

		return ( FALSE );
	}

	usbbase->usb_Library.lib_OpenCnt++;
	usbbase->usb_AudioDevice = audio;

	IExec->AddDevice ( (PTR)audio );

	IExec->AddDevice ( (PTR)video );

	IExec->DebugPrintF ( "USB : " AUDIO_DEVICE_NAME " and " VIDEO_DEVICE_NAME " ready\n" );

	return ( TRUE );
}

// --
