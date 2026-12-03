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

SEC_CODE S32 MSD_Cmd_0017_TD_Eject( struct USBBase *usbbase, struct MSDDevice *msddev, struct IOStdReq *ioreq )
{
struct DoBulkResult result;
struct DoBulkStruct dbs;
struct MSDDisk *msddisk;
U32 generation;
S32 ready;

	TASK_NAME_ENTER( "MSD : TD_Eject" );

	msddisk = (PTR) ioreq->io_Unit;
	ioreq->io_Actual = 0;

	if ( ( msddev->msddev_Detached ) || ( ! msddisk ) )
	{
		ioreq->io_Error = TDERR_DiskChanged;
		goto bailout;
	}

	if ( ( ! msddisk->msddisk_Removable ) || ( msddev->msddev_SubClass == MSD_SubClass_UFI ) )
	{
		ioreq->io_Error = IOERR_NOCMD;
		goto bailout;
	}

	if ( ioreq->io_Length > 1 )
	{
		ioreq->io_Error = IOERR_BADLENGTH;
		goto bailout;
	}

	if ( ioreq->io_Length )
	{
		generation = msddisk->msddisk_DiskChangeCount;

		ready = MSD_Disk_MediaCheck( usbbase, msddisk );

		if ( ( ! ready ) || ( generation != msddisk->msddisk_DiskChangeCount ) )
		{
			ioreq->io_Error = TDERR_DiskChanged;
			goto bailout;
		}

		ioreq->io_Error = MSD_Disk_Flush( usbbase, msddisk );

		if ( ioreq->io_Error )
		{
			goto bailout;
		}
	}

	MEM_SET( & dbs, 0, sizeof( dbs ) );
	dbs.dbs_Result = &result;
	dbs.dbs_Command_Length = 6;
	dbs.cmd[0] = 0x1b;
	dbs.cmd[4] = ( ioreq->io_Length ) ? 0x02 : 0x03;

	if ( ! MSD_Disk_DoBulk( usbbase, msddisk, & dbs ) )
	{
		ioreq->io_Error = MSD_Disk_CommandError( usbbase, msddisk, &result );
		goto bailout;
	}

	if ( ioreq->io_Length )
	{
		MSD_Disk_MediaLost( usbbase, msddisk );
	}
	else
	{
		MSD_Disk_MediaCheck( usbbase, msddisk );
	}

	ioreq->io_Error = 0;

bailout:
	TASK_NAME_LEAVE();

	return ( TRUE );
}

// --
