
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
MSD_Disk_TestUnitReady( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	struct DoBulkResult result;
	struct DoBulkResult sense_result;
	struct MSDDevice *msddev;

	U32 tries;
	U8 sense[18];
	U8 key;
	U8 asc;
	U8 ascq;

	TASK_NAME_ENTER( "MSD_Disk_TestUnitReady" );

	msddev = msddisk->msddisk_MSDDev;

	for ( tries = 0; tries < 30; tries++ )
	{
		if ( ( msddev->msddev_Detached ) || ( msddev->msddev_Register->reg_Function->fkt_Detach ) ||
			( ( msddev->msddev_Protocol == MSD_Protocol_UAS ) && ( msddev->msddev_RecoveryRequired ) ) )
		{
			break;
		}

		if ( MSD_SCSI_TestUnitReady( usbbase, msddisk, &result ) )
		{
			TASK_NAME_LEAVE();

			return ( TRUE );
		}

		if ( ( result.csw_Valid ) && ( result.csw_Status == MSDCSW_Status_CmdFailed ) &&
			( ( ! result.SCSIStatusValid ) || ( result.SCSIStatus == 0x02 ) ) &&
			( MSD_SCSI_RequestSense( usbbase, msddisk, &sense_result, sense, sizeof( sense ) ) ) &&
			( MSD_SCSI_DecodeSense( sense, sense_result.csw_DataActual, &key, &asc, &ascq ) ) )
		{
			if ( ( key == 0x02 ) && ( asc == 0x3a ) )
			{
				break;
			}

			if ( ( key == 0x02 ) && ( asc == 0x04 ) )
			{
				MISC_MICRODELAY( 250 * 1000 );
				continue;
			}
		}

		MISC_MICRODELAY( 100 * 1000 );
	}

	MSDDEBUG( "MSD: interface %lu LUN %lu did not become ready after %lu attempts\n",
		msddev->msddev_InterfaceNr, msddisk->msddisk_Lun, tries );

	TASK_NAME_LEAVE();

	return ( FALSE );
}

// --
