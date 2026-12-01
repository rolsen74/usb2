
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include <devices/usb2defaults.h>

// --

SEC_CODE static U32
_main_Attr_Set( struct USB2IFace *Self, USB2_ID id, U32 tag, PTR buffer, U32 buffersize )
{
	struct USBBase *usbbase;

	U32 mode;

	usbbase = (PTR) Self->Data.LibBase;

#ifdef DRV_HUB
	if ( ( tag == USB2Tag_Attr_DFUDetach ) && ( buffer ) && ( buffersize == sizeof( struct USB2_DFUDetach ) ) )
	{
		USB2_DFUDetach( usbbase, id, buffer );

		return ( buffersize );
	}
#endif

#ifdef DRV_MSD
	if ( ( tag == USB2Tag_Attr_MSDQuirks ) && ( ! id ) && ( buffer ) )
	{
		return ( MSD_SetQuirkOverrides( usbbase, buffer, buffersize ) );
	}
#endif

	if ( ( tag == USB2Tag_Attr_Notifications ) && ( ! id ) && ( buffer ) && ( buffersize == sizeof( mode ) ) )
	{
		MEM_COPY( buffer, &mode, sizeof( mode ) );

		if ( ! ( mode & ~USB2_NOTIFY_MASK ) )
		{
			USB2_Set_Device_Alerts( usbbase, NULL, mode );

			return ( buffersize );
		}

		return ( 0 );
	}

	if ( ( tag == USB2Tag_Attr_NotificationPrefs ) && ( ! id ) && ( buffer ) &&
		( buffersize == sizeof( struct USB2_NotificationPrefs ) ) && ( USB2_ValidNotificationPrefs( buffer ) ) )
	{
		USB2_Set_Device_Alerts( usbbase, buffer, 0 );

		return ( buffersize );
	}

	if ( ( tag == USB2Tag_Attr_DevicePrefs ) && ( ! id ) && ( buffer ) &&
		( buffersize == sizeof( struct USB2_DevicePrefs ) ) && ( USB2_SetDevicePrefs( usbbase, buffer ) ) )
	{
		return ( buffersize );
	}

#ifdef DRV_HID
	if ( tag == USB2Tag_Attr_PIDTransfer )
	{
		return ( HID_PID_Submit( usbbase, id, buffer, buffersize ) );
	}

	if ( tag == USB2Tag_Attr_PIDGain )
	{
		return ( HID_PID_SubmitGain( usbbase, id, buffer, buffersize ) );
	}

	if ( ( ! id ) && ( buffer ) && ( buffersize == sizeof( mode ) ) &&
		( ( tag == USB2Tag_Attr_NumLockMode ) || ( tag == USB2Tag_Attr_CapsLockMode ) ) )
	{
		MEM_COPY( buffer, &mode, sizeof( mode ) );

		if ( ( tag == USB2Tag_Attr_NumLockMode ) && ( mode < USB2_NUMLOCK_COUNT ) )
		{
			HID_Set_NumLock( usbbase, mode, TRUE );

			return ( buffersize );
		}

		if ( ( tag == USB2Tag_Attr_CapsLockMode ) && ( mode < USB2_CAPSLOCK_COUNT ) )
		{
			HID_Set_CapsLock( usbbase, mode, TRUE );

			return ( buffersize );
		}
	}
#endif

	if ( ( tag == USB2Tag_Attr_IOCaptureFilter ) && ( buffer ) && ( buffersize == sizeof( struct USB2_IOCaptureFilter ) ) )
	{
		if ( USB2_Notify_SetIOFilter( usbbase, buffer ) )
		{
			return ( buffersize );
		}
	}

	return ( 0 );
}

// --
