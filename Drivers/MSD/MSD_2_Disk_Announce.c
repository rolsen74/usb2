
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "MSD.h"

// --

SEC_CODE void
MSD_Disk_Announce( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	struct MounterIFace *mounter;

	S32 optical;
	S32 announced;

	if ( ( msddisk->msddisk_Announced ) || ( msddisk->msddisk_MSDDev->msddev_Detached ) ||
		( msddisk->msddisk_MountPolicy == USB2_STORAGE_MANUAL ) ||
		( msddisk->msddisk_MSDDev->msddev_Register->reg_Function->fkt_Detach ) ||
		( msddisk->msddisk_MSDDev->msddev_Register->reg_Function->fkt_PortRecovery ) )
	{
		return;
	}

	optical = MSD_IsOptical( msddisk );

	// The initial mount scan needs readable optical media.
	if ( ( optical ) && ( ( ! msddisk->msddisk_MediaPresent ) || ( ! msddisk->msddisk_Block_Size ) ) )
	{
		MSDDEBUG( "MSD: unit %lu LUN %lu deferring optical mounter announcement until media is ready\n",
			msddisk->msddisk_UnitNr, msddisk->msddisk_Lun );

		return;
	}

	// A missing mounter leaves the raw unit available to callers.
	SEMAPHORE_OBTAIN( &usbbase->usb_MSDSemaphore );

	if ( ! usbbase->usb_MounterBase )
	{
		usbbase->usb_MounterBase = usbbase->usb_IExec->OpenLibrary( "mounter.library", 0 );
	}

	if ( ( usbbase->usb_MounterBase ) && ( ! usbbase->usb_IMounter ) )
	{
		usbbase->usb_IMounter = (PTR) usbbase->usb_IExec->GetInterface( usbbase->usb_MounterBase, "main", 1, NULL );
	}

	mounter = usbbase->usb_IMounter;
	msddisk->msddisk_AnnounceDelay = 5;

	SEMAPHORE_RELEASE( &usbbase->usb_MSDSemaphore );

	if ( ! mounter )
	{
		return;
	}

	announced = mounter->AnnounceDeviceTags( MSD_Device_Name, msddisk->msddisk_UnitNr,
		MNTA_DosNamePrefixHint, "USB", TAG_END );

	msddisk->msddisk_Announced = announced ? TRUE : FALSE;

	MSDDEBUG( "MSD: unit %lu LUN %lu media %lu, mounter announce %ld\n",
		msddisk->msddisk_UnitNr, msddisk->msddisk_Lun, (U32) msddisk->msddisk_MediaPresent, announced );
}

// --
