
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

SEC_CODE static S32
MediaCommand( const struct IOStdReq *ioreq )
{
	switch ( ioreq->io_Command )
	{
		case CMD_WRITE:
		case TD_WRITE64:
		case NSCMD_TD_WRITE64:
		case TD_FORMAT:
		case TD_FORMAT64:
		case NSCMD_TD_FORMAT64:
		case ETD_WRITE:
		case ETD_FORMAT:
		case NSCMD_ETD_WRITE64:
		case NSCMD_ETD_FORMAT64:
		case CMD_UPDATE:
		case ETD_UPDATE:
		case TD_EJECT:
		case TD_MOTOR:
		case ETD_MOTOR:
			return ( TRUE );

		case HD_SCSICMD:
			return ( MSD_SCSI_MediaCommand( ioreq ) );
	}

	return ( FALSE );
}

// --

SEC_CODE static struct IOStdReq *
ExtractQueued( struct USBBase *usbbase, struct MSDDisk *msddisk, struct IOStdReq *wanted, struct List *removed, S32 all )
{
	struct USB2_MsgPort *port;
	struct MSDDevice *msddev;
	struct IOStdReq *ioreq;
	struct ExecIFace *IExec;
	struct List *queue;
	struct Node *node;
	struct Node *next;

	IExec = usbbase->usb_IExec;
	ioreq = NULL;

	SEMAPHORE_OBTAIN( &msddisk->msddisk_MSDBase->msdbase_MSDDisk_Semaphore );

	port = msddisk->msddisk_MsgPort_Begin;

	if ( port )
	{
		queue = &port->ump_MsgPort.mp_MsgList;

		for ( node = IExec->GetHead( queue ); node; node = next )
		{
			next = IExec->GetSucc( node );
			ioreq = (PTR) node;

			if ( ( wanted == ioreq ) ||
				( ( ! wanted ) && ( ioreq->io_Unit == (PTR) msddisk ) && ( ( all ) || ( MediaCommand( ioreq ) ) ) ) )
			{
				IExec->Remove( node );

				if ( wanted )
				{
					break;
				}

				IExec->AddTail( removed, node );
			}
		}

		if ( ! node )
		{
			ioreq = NULL;
		}
	}

	msddev = msddisk->msddisk_MSDDev;

	if ( ( wanted ) && ( ! ioreq ) && ( msddev->msddev_ActiveRequest == wanted ) )
	{
		msddev->msddev_AbortActive = TRUE;

		if ( msddev->msddev_ActiveTransfer )
		{
			IO_ABORT( msddev->msddev_ActiveTransfer );
		}
	}

	SEMAPHORE_RELEASE( &msddisk->msddisk_MSDBase->msdbase_MSDDisk_Semaphore );

	return ( ioreq );
}

// --

SEC_CODE struct IOStdReq *
MSD_Queue_Remove( struct USBBase *usbbase, struct MSDDisk *msddisk, struct IOStdReq *wanted )
{
	return ( ExtractQueued( usbbase, msddisk, wanted, NULL, FALSE ) );
}

// --

SEC_CODE void
MSD_Disk_CancelWrites( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	struct IOStdReq *ioreq;
	struct List removed;

	usbbase->usb_IExec->NewList( &removed );

	// Only the worker detects media changes. It owns the active request.
	ExtractQueued( usbbase, msddisk, NULL, &removed, FALSE );

	while ( ( ioreq = (PTR) usbbase->usb_IExec->RemHead( &removed ) ) )
	{
		ioreq->io_Actual = 0;
		ioreq->io_Error = TDERR_DiskChanged;

		MSGPORT_REPLYMSG( ioreq );
	}
}

// --

SEC_CODE void
MSD_Disk_AbortQueued( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	struct IOStdReq *ioreq;
	struct List removed;

	usbbase->usb_IExec->NewList( &removed );

	ExtractQueued( usbbase, msddisk, NULL, &removed, TRUE );

	while ( ( ioreq = (PTR) usbbase->usb_IExec->RemHead( &removed ) ) )
	{
		ioreq->io_Actual = 0;
		ioreq->io_Error = IOERR_ABORTED;

		MSGPORT_REPLYMSG( ioreq );
	}
}

// --
