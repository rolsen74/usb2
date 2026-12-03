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

SEC_CODE S32 MSD_Cmd_0004_CMD_Update( struct USBBase *usbbase, struct MSDDevice *msddev UNUSED, struct IOStdReq *ioreq )
{
struct MSDDisk *msddisk;

	TASK_NAME_ENTER( "MSD : CMD_Update" );

	msddisk = (PTR) ioreq->io_Unit;
	ioreq->io_Actual = 0;

	ioreq->io_Error = MSD_Disk_Flush( usbbase, msddisk );

	TASK_NAME_LEAVE();

	return ( TRUE );
}

// --
