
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
MSD_Disk_Publish( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	struct MSDBase *msdbase;
	struct MSDDevice *msddev;
	struct USB2UnitIdentity identity;
	struct USB2UnitSearch search;

	U32 unit_nr;
	U32 index;

	msdbase = msddisk->msddisk_MSDBase;
	msddev = msddisk->msddisk_MSDDev;

	USB2_ReadUnitIdentity( &identity, msddev->msddev_StartMsg, msddisk->msddisk_Lun );

	USB2_InitUnitSearch( &search, MAX_MSD_UNITS );

	SEMAPHORE_OBTAIN( & msdbase->msdbase_MSDDisk_Semaphore );

	for ( index = 0; index < MAX_MSD_UNITS; index++ )
	{
		if ( ! msdbase->msdbase_MSDDisk_Units[index] )
		{
			USB2_ConsiderUnit( &search, &msdbase->msdbase_Identity[index], &identity, index,
				msdbase->msdbase_Reserved[index] != 0 );
		}
	}

	unit_nr = USB2_SelectUnit( &search );

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	if ( ( msddev->msddev_Detached ) || ( msddev->msddev_Register->reg_Function->fkt_Detach ) ||
		( msddev->msddev_Register->reg_Function->fkt_PortRecovery ) )
	{
		SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

		SEMAPHORE_RELEASE( &msdbase->msdbase_MSDDisk_Semaphore );

		return ( FALSE );
	}

	if ( unit_nr < MAX_MSD_UNITS )
	{
		MEM_COPY( &identity, &msdbase->msdbase_Identity[unit_nr], sizeof( identity ) );

		msddisk->msddisk_UnitNr = unit_nr;
		msdbase->msdbase_MSDDisk_Units[unit_nr] = msddisk;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	SEMAPHORE_RELEASE( &msdbase->msdbase_MSDDisk_Semaphore );

	if ( unit_nr >= MAX_MSD_UNITS )
	{
		USBERROR( "MSD: no free unit slots" );

		return ( FALSE );
	}

	MSDDEBUG( "MSD: published unit %lu, interface %lu LUN %lu\n", unit_nr, msddev->msddev_InterfaceNr, msddisk->msddisk_Lun );

	return ( TRUE );
}

// --
