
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

SEC_CODE U32
USB2_GetAHIPlaybackVolume( struct USBBase *usbbase, U32 unit )
{
	struct Task *task;

	U32 *current;
	U32 level;

	current = unit ? &usbbase->usb_AHIUnitLevels[unit - 1] : &usbbase->usb_AHIPlaybackVolume;
	level = __atomic_load_n( current, __ATOMIC_RELAXED );

	if ( ( level & ~USB2_AHI_PLAYBACK_MUTED ) <= USB2_AHI_PLAYBACK_VOLUME_FULL )
	{
		return ( level );
	}

	task = TASK_FIND();

	if ( ( ! usbbase->usb_IDOS ) || ( ! task ) || ( task->tc_Node.ln_Type != NT_PROCESS ) )
	{
		return ( level );
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_AHIPlaybackVolumeLock );

	// A live change can initialize the cache before this reader acquires the lock.
	level = __atomic_load_n( current, __ATOMIC_RELAXED );

	if ( ( level & ~USB2_AHI_PLAYBACK_MUTED ) > USB2_AHI_PLAYBACK_VOLUME_FULL )
	{
		level = USB2_ReadAHIUnitLevel( usbbase->usb_IDOS, unit );

		__atomic_store_n( current, level, __ATOMIC_RELAXED );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_AHIPlaybackVolumeLock );

	return ( level );
}
