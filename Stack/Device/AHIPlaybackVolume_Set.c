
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

SEC_CODE S32
USB2_SetAHIPlaybackVolume( struct USBBase *usbbase, U32 unit, U32 level, U32 save, U32 expected, BOOL preserveMute )
{
	struct Task *task;
	const struct USB2AHILevelPath *path;

	U32 *current;
	U32 previous;
	U8 volume;
	U8 restore;
	U8 archive[2];
	S32 archiveSize;
	BOOL restoreArchive;
	S32 stored;

	task = TASK_FIND();

	if ( ( unit >= USB2_AHI_UNIT_COUNT ) || ( save > 1 ) || ( ( level == USB2_AHI_PLAYBACK_VOLUME_CURRENT ) && ( ! save ) ) ||
		( ! usbbase->usb_IDOS ) || ( ! task ) || ( task->tc_Node.ln_Type != NT_PROCESS ) )
	{
		return ( 0 );
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_AHIPlaybackVolumeLock );

	path = USB2_AHILevelPath( unit );
	current = unit ? &usbbase->usb_AHIUnitLevels[unit - 1] : &usbbase->usb_AHIPlaybackVolume;

	previous = __atomic_load_n( current, __ATOMIC_RELAXED );

	if ( ( previous & ~USB2_AHI_PLAYBACK_MUTED ) > USB2_AHI_PLAYBACK_VOLUME_FULL )
	{
		previous = USB2_ReadAHIUnitLevel( usbbase->usb_IDOS, unit );

		__atomic_store_n( current, previous, __ATOMIC_RELAXED );
	}

	if ( ( expected != USB2_AHI_PLAYBACK_UNCONDITIONAL ) && ( expected != previous ) )
	{
		stored = TRUE;

		goto bailout;
	}

	if ( level == USB2_AHI_PLAYBACK_VOLUME_CURRENT )
	{
		level = previous;
	}
	else if ( preserveMute )
	{
		level |= previous & USB2_AHI_PLAYBACK_MUTED;
	}

	volume = level & ~USB2_AHI_PLAYBACK_MUTED;

	if ( ( ! save ) && ( volume == ( previous & ~USB2_AHI_PLAYBACK_MUTED ) ) )
	{
		__atomic_store_n( current, level, __ATOMIC_RELAXED );

		stored = TRUE;

		goto bailout;
	}

	restoreArchive = FALSE;

	if ( save )
	{
		archiveSize = USB2_ReadEnvArchive( usbbase->usb_IDOS, path->Archive,
			(PTR) archive, sizeof( archive ) );

		restoreArchive = ( archiveSize >= 0 ) || USB2_EnvMissing( usbbase->usb_IDOS, archiveSize );

		if ( ( archiveSize != 1 ) || ( archive[0] > USB2_AHI_PLAYBACK_VOLUME_FULL ) )
		{
			archive[0] = USB2_AHI_PLAYBACK_VOLUME_FULL;
		}
	}

	stored = USB2_SetEnv( usbbase->usb_IDOS, path->Env, (PTR) &volume,
		sizeof( volume ), GVF_GLOBAL_ONLY | GVF_BINARY_VAR | ( save ? GVF_SAVE_VAR : 0 ) );

	if ( stored )
	{
		__atomic_store_n( current, level, __ATOMIC_RELAXED );
	}
	else
	{
		// Restore the previous archived gain, or unity on a failed first Save.
		if ( restoreArchive )
		{
			USB2_SetEnv( usbbase->usb_IDOS, path->Env, (PTR) archive, 1,
				GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_SAVE_VAR );
		}

		restore = previous & ~USB2_AHI_PLAYBACK_MUTED;

		USB2_SetEnv( usbbase->usb_IDOS, path->Env, (PTR) &restore,
			sizeof( restore ), GVF_GLOBAL_ONLY | GVF_BINARY_VAR );
	}

bailout:
	SEMAPHORE_RELEASE( &usbbase->usb_AHIPlaybackVolumeLock );

	return ( stored );
}

// --
