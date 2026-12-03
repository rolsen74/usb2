
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"

// --

SEC_CODE void
HID_Media_Volume( struct USBBase *usbbase, U32 pressed )
{
	U32 previous;
	U32 next;
	U32 percent;

	SEMAPHORE_OBTAIN( &usbbase->usb_AHIPlaybackVolumeLock );

	previous = __atomic_load_n( &usbbase->usb_AHIPlaybackVolume, __ATOMIC_RELAXED );
	percent = previous & ~USB2_AHI_PLAYBACK_MUTED;

	if ( percent > USB2_AHI_PLAYBACK_VOLUME_FULL )
	{
		goto bailout;
	}

	if ( pressed & 2 )
	{
		percent = MIN( percent + 5, USB2_AHI_PLAYBACK_VOLUME_FULL );
	}

	if ( pressed & 4 )
	{
		percent -= MIN( percent, 5U );
	}

	next = percent | ( ( previous ^ ( ( pressed & 1 ) ? USB2_AHI_PLAYBACK_MUTED : 0 ) ) & USB2_AHI_PLAYBACK_MUTED );

	if ( next != previous )
	{
		// The AHI setter takes this same recursive Exec semaphore.
		USB2_SetAHIPlaybackVolume( usbbase, 0, next, FALSE, previous, FALSE );
	}

bailout:

	SEMAPHORE_RELEASE( &usbbase->usb_AHIPlaybackVolumeLock );
}

// --
