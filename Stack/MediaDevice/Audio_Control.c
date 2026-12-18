
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"

// --

SEC_CODE U32
MediaAudio_GetAttr ( struct USB2AudioControlIFace * Self, U32 unit, U32 tag, PTR data, U32 size )
{
	struct USB2MediaDevice * base;

	switch ( tag )
	{
		case USB2Tag_Attr_AHIUnitControl:
		case USB2Tag_Attr_AHIUnitPeak:
		case USB2Tag_Attr_AudioPlaybackPeak:
		case USB2Tag_Attr_AudioPlaybackPeakWindow:
		case USB2Tag_Attr_AudioCapturePeak:
		{
			base = (PTR)Self->Data.LibBase;

			return ( base->USB->usb_IUSB2->USB2_Attr_Get ( unit, tag, data, size ) );
		}
	}

	return ( 0 );
}

// --

SEC_CODE U32
MediaAudio_SetAttr ( struct USB2AudioControlIFace * Self, U32 unit, U32 tag, PTR data, U32 size )
{
	struct USB2MediaDevice * base;

	switch ( tag )
	{
		case USB2Tag_Attr_AHIUnitControl:
		case USB2Tag_Attr_AudioPlaybackPeak:
		{
			base = (PTR)Self->Data.LibBase;

			return ( base->USB->usb_IUSB2->USB2_Attr_Set ( unit, tag, data, size ) );
		}
	}

	return ( 0 );
}

// --

SEC_CODE PTR
MediaAudio_AddUSBNotify ( struct USB2AudioControlIFace * Self, struct MsgPort * port )
{
	struct USB2MediaDevice * base;

	base = (PTR)Self->Data.LibBase;

	return ( base->USB->usb_IUSB2->USB2_Notify_Add ( USBNT_Function, port ) );
}

// --

SEC_CODE void
MediaAudio_RemoveUSBNotify ( struct USB2AudioControlIFace * Self, PTR subscription )
{
	struct USB2MediaDevice * base;

	base = (PTR)Self->Data.LibBase;

	base->USB->usb_IUSB2->USB2_Notify_Remove ( subscription );
}
