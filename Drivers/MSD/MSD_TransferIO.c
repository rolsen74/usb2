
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
MSD_TransferIO( struct USBBase *usbbase, struct MSDDevice *msddev, struct USB2_IORequest *ioreq )
{
	struct USB2_Semaphore *lock;

	lock = &msddev->msddev_MSDBase->msdbase_MSDDisk_Semaphore;

	SEMAPHORE_OBTAIN( lock );

	if ( msddev->msddev_AbortActive )
	{
		SEMAPHORE_RELEASE( lock );

		ioreq->io_Error = IOERR_ABORTED;
		ioreq->io_Actual = 0;

		return ( FALSE );
	}

	msddev->msddev_ActiveTransfer = ioreq;

	IO_SEND( ioreq );

	SEMAPHORE_RELEASE( lock );

	usbbase->usb_IExec->WaitIO( (PTR) ioreq );

	SEMAPHORE_OBTAIN( lock );

	msddev->msddev_ActiveTransfer = NULL;

	SEMAPHORE_RELEASE( lock );

	return ( TRUE );
}

// --
