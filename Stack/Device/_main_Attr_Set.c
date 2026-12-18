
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

#ifdef DRV_HID
SEC_CODE U32 HID_Touch_Calibration( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size, S32 write );
#endif

// --

SEC_CODE static U32
_main_Attr_Set( struct USB2IFace *Self, USB2_ID id, U32 tag, PTR buffer, U32 buffersize )
{
	struct USBBase *usbbase;

	U32 mode;

	usbbase = (PTR) Self->Data.LibBase;

	if ( ( tag == USB2Tag_Attr_AHIUnitPeak ) || ( tag == USB2Tag_Attr_AudioPlaybackPeak ) ||
		( tag == USB2Tag_Attr_AudioCapturePeak ) )
	{
		U32 *meter;
		U32 peak;
		U32 current;
		U32 next;

		if ( ( id >= ( ( tag == USB2Tag_Attr_AHIUnitPeak ) ? USB2_AHI_UNIT_COUNT * 2 : 1 ) ) ||
			( ! buffer ) || ( buffersize != sizeof( peak ) ) )
		{
			return ( 0 );
		}

		MEM_COPY( buffer, &peak, sizeof( peak ) );

		if ( peak > 32768 )
		{
			return ( 0 );
		}

		meter = ( tag == USB2Tag_Attr_AHIUnitPeak ) ? &usbbase->usb_AHIUnitPeaks[id] :
			( tag == USB2Tag_Attr_AudioPlaybackPeak ) ? &usbbase->usb_AudioPlaybackPeak : &usbbase->usb_AudioCapturePeak;

		if ( tag == USB2Tag_Attr_AudioPlaybackPeak )
		{
			SEMAPHORE_OBTAIN( &usbbase->usb_AudioPlaybackPeakLock );

			current = __atomic_load_n( meter, __ATOMIC_RELAXED );
			next = ( ( current + 0x10000U ) & 0xffff0000U ) | peak;
			usbbase->usb_AudioPlaybackPeaks[( next >> 16 ) % USB2_AUDIO_PEAK_HISTORY] = peak;

			__atomic_store_n( meter, next, __ATOMIC_RELAXED );

			SEMAPHORE_RELEASE( &usbbase->usb_AudioPlaybackPeakLock );

			return ( sizeof( peak ) );
		}

		current = __atomic_load_n( meter, __ATOMIC_RELAXED );

		do
		{
			next = ( ( current + 0x10000U ) & 0xffff0000U ) | peak;
		}
		while( ! __atomic_compare_exchange_n( meter, &current, next,
			FALSE, __ATOMIC_RELAXED, __ATOMIC_RELAXED ) );

		return ( sizeof( peak ) );
	}

	if ( ( tag == USB2Tag_Attr_AHIPlaybackRoute ) && ( ! id ) && ( buffer ) &&
		( buffersize == sizeof( struct USB2_AHIPlaybackRouteUpdate ) ) )
	{
		struct USB2_AHIPlaybackRouteUpdate update;

		MEM_COPY( buffer, &update, sizeof( update ) );

		return ( USB2_SetAHIPlaybackRoute( usbbase, &update ) ? sizeof( update ) : 0 );
	}

#ifdef DRV_HID
	if ( tag == USB2Tag_Attr_HIDPointerButtons )
	{
		return ( HID_Set_Registered_Buttons( usbbase, id, buffer, buffersize ) );
	}

	if ( tag == USB2Tag_Attr_HIDTouchCalibration )
	{
		return ( HID_Touch_Calibration( usbbase, id, buffer, buffersize, TRUE ) );
	}
#endif

#ifdef DRV_HUB
	if ( ( tag == USB2Tag_Attr_PortPower ) && ( buffer ) && ( buffersize == sizeof( struct USB2_PortPower ) ) )
	{
		USB2_PortPower( usbbase, id, buffer );

		return ( buffersize );
	}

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

	if ( ( tag == USB2Tag_Attr_AHIPlaybackVolume ) && ( ! id ) && ( buffer ) &&
		( buffersize == sizeof( struct USB2_AHIPlaybackVolume ) ) )
	{
		struct USB2_AHIPlaybackVolume settings;

		MEM_COPY( buffer, &settings, sizeof( settings ) );

		if ( ( settings.Percent > USB2_AHI_PLAYBACK_VOLUME_FULL ) &&
			( settings.Percent != USB2_AHI_PLAYBACK_VOLUME_CURRENT ) )
		{
			return ( 0 );
		}

		return ( USB2_SetAHIPlaybackVolume( usbbase, 0, settings.Percent, settings.Save,
			USB2_AHI_PLAYBACK_UNCONDITIONAL, TRUE ) ? sizeof( settings ) : 0 );
	}

	if ( ( ( tag == USB2Tag_Attr_AHIPlaybackControl ) || ( tag == USB2Tag_Attr_AHIUnitLevel ) ) &&
		( id < USB2_AHI_UNIT_COUNT ) && ( buffer ) &&
		( buffersize == sizeof( struct USB2_AHIPlaybackControl ) ) )
	{
		struct USB2_AHIPlaybackControl settings;

		MEM_COPY( buffer, &settings, sizeof( settings ) );

		if ( ( tag == USB2Tag_Attr_AHIUnitLevel ? settings.Level :
			( settings.Level & ~USB2_AHI_PLAYBACK_MUTED ) ) > USB2_AHI_PLAYBACK_VOLUME_FULL )
		{
			return ( 0 );
		}

		return ( USB2_SetAHIPlaybackVolume( usbbase, id, settings.Level, settings.Save,
			settings.Expected, FALSE ) ? sizeof( settings ) : 0 );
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
	if ( ( tag == USB2Tag_Attr_PIDTransfer ) || ( tag == USB2Tag_Attr_HIDReportTransfer ) )
	{
		return ( HID_PID_Submit( usbbase, id, buffer, buffersize, tag == USB2Tag_Attr_HIDReportTransfer ) );
	}

	if ( tag == USB2Tag_Attr_PIDAllocate )
	{
		return ( HID_PID_SubmitAllocate( usbbase, id, buffer, buffersize ) );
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
