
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
MSD_Manager_AbortIO( struct DeviceManagerInterface *Self, struct IOStdReq *ioreq )
{
	struct MSDBase *msdbase;
	struct USBBase *usbbase;
	struct MSDDisk *msddisk;
	struct IOStdReq *registered;

	if ( ( ! ioreq ) || ( ! ioreq->io_Unit ) )
	{
		return;
	}

	msdbase = (PTR) Self->Data.LibBase;
	usbbase = msdbase->msdbase_usbbase;
	msddisk = (PTR) ioreq->io_Unit;

	if ( ioreq->io_Command == TD_ADDCHANGEINT )
	{
		if ( MSD_Disk_RemoveChangeInt( usbbase, msddisk, ioreq ) )
		{
			ioreq->io_Error = IOERR_ABORTED;
			ioreq->io_Actual = 0;

			MSGPORT_REPLYMSG( ioreq );
		}

		return;
	}

	if ( ioreq->io_Command == NSCMD_TD_ADDSTATCALLBACK )
	{
		usbbase->usb_IExec->ObtainSemaphore( &msddisk->msddisk_StatSemaphore );

		registered = MSD_Disk_RemoveStatCallback( usbbase, msddisk, ioreq, NULL );

		if ( registered )
		{
			registered->io_Error = IOERR_ABORTED;
			registered->io_Actual = 0;

			MSGPORT_REPLYMSG( registered );
		}

		usbbase->usb_IExec->ReleaseSemaphore( &msddisk->msddisk_StatSemaphore );

		return;
	}

	registered = MSD_Queue_Remove( usbbase, msddisk, ioreq );

	if ( registered )
	{
		registered->io_Error = IOERR_ABORTED;
		registered->io_Actual = 0;

		MSGPORT_REPLYMSG( registered );
	}
}

// --
