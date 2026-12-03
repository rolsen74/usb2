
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

SEC_CODE S32
MSD_Disk_Flush( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	struct DoBulkResult result;
	struct MSDDevice *msddev;

	if ( ( ! msddisk ) || ( ! msddisk->msddisk_MediaPresent ) )
	{
		return ( TDERR_DiskChanged );
	}

	msddev = msddisk->msddisk_MSDDev;

	if ( msddev->msddev_Detached )
	{
		return ( TDERR_DiskChanged );
	}

	if ( ( msddisk->msddisk_MountPolicy == USB2_STORAGE_READONLY ) || ( msddisk->msddisk_DeviceType == DG_CDROM ) ||
		( msddev->msddev_SubClass == MSD_SubClass_UFI ) )
	{
		return ( 0 );
	}

	MSD_SCSI_GetCacheMode( usbbase, msddisk );

	if ( ( ! msddisk->msddisk_MediaPresent ) || ( msddev->msddev_Detached ) )
	{
		return ( TDERR_DiskChanged );
	}

	if ( msddisk->msddisk_CacheDisabled )
	{
		return ( 0 );
	}

	if ( ! MSD_SCSI_SynchronizeCache( usbbase, msddisk, &result ) )
	{
		return ( MSD_Disk_CommandError( usbbase, msddisk, &result ) );
	}

	return ( 0 );
}

// --
