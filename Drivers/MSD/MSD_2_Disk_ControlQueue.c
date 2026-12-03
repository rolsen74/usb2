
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
MSD_Disk_ControlQueue( struct USBBase *usbbase, struct MSDDisk *msddisk, U16 command )
{
	struct USB2_MsgPort *port;
	struct MSDBase *msdbase;

	if ( ! msddisk )
	{
		return ( TDERR_BadUnitNum );
	}

	msdbase = msddisk->msddisk_MSDBase;

	SEMAPHORE_OBTAIN( &msdbase->msdbase_MSDDisk_Semaphore );

	port = msddisk->msddisk_MsgPort_Begin;

	if ( ! port )
	{
		SEMAPHORE_RELEASE( &msdbase->msdbase_MSDDisk_Semaphore );

		return ( TDERR_DiskChanged );
	}

	if ( command == CMD_STOP )
	{
		msddisk->msddisk_QueueStopped = TRUE;
	}
	else if ( command == CMD_START )
	{
		msddisk->msddisk_QueueStopped = FALSE;

		TASK_SIGNAL( port->ump_MsgPort.mp_SigTask, port->ump_Signal.sig_Signal_Mask );
	}

	SEMAPHORE_RELEASE( &msdbase->msdbase_MSDDisk_Semaphore );

	if ( command == CMD_FLUSH )
	{
		MSD_Disk_AbortQueued( usbbase, msddisk );
	}

	return ( 0 );
}

// --
