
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
MSD_Disk_MediaLost( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	if ( ( msddisk->msddisk_Removable ) && ( msddisk->msddisk_MediaPresent ) )
	{
		msddisk->msddisk_MediaPresent = FALSE;
		msddisk->msddisk_TotalBlocks = 0;
		msddisk->msddisk_Block_Size = 0;
		msddisk->msddisk_Block_Mask = 0;
		msddisk->msddisk_Block_Shift = 0;
		msddisk->msddisk_DiskChangeCount++;

		MSD_Disk_CancelWrites( usbbase, msddisk );

		MSD_Disk_NotifyChange( usbbase, msddisk );
	}
}

// --
