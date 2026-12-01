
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

#ifdef MSD_UAS

#define UAS_COMMAND 0x01
#define UAS_STATUS 0x03
#define UAS_READ_READY 0x06
#define UAS_WRITE_READY 0x07

// --

static S32
Transfer( struct USBBase *usbbase, struct USB2_EPResource *endpoint, BOOL read, PTR data, U32 length, S32 *error )
{
	struct USB2_IORequest *io;

	io = endpoint->IORequests[0];
	io->io_Command = read ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = length;
	io->io_TimeOut = 5000000U;

	IO_DO( io );

	io->io_Data = NULL;

	*error = io->io_Error;

	if ( ( io->io_Error ) || ( io->io_Actual > length ) || ( ( ! read ) && ( io->io_Actual != length ) ) )
	{
		return ( -1 );
	}

	return ( io->io_Actual );
}

// --

static S32
ReadStatus( struct USBBase *usbbase, struct MSDDevice *msddev, U8 *status, U32 length, U16 tag, S32 *error )
{
	S32 actual;

	actual = Transfer( usbbase, msddev->msddev_UASStatus, TRUE, status, length, error );

	if ( ( actual < 4 ) || ( status[2] != ( tag >> 8 ) ) || ( status[3] != (U8) tag ) )
	{
		return ( -1 );
	}

	return ( actual );
}

// --

static void
Complete( struct DoBulkStruct *dbs, U32 actual, U8 status )
{
	struct DoBulkResult *result;

	dbs->dbs_Data_Actual = actual;
	result = dbs->dbs_Result;

	if ( result )
	{
		result->CommandSent = TRUE;
		result->csw_Valid = TRUE;
		result->csw_SigOK = TRUE;
		result->csw_TagOK = TRUE;
		result->csw_Status = status;
		result->csw_DataActual = actual;
		result->csw_DataResidue = dbs->dbs_Data_Length - actual;
	}
}

// --

SEC_CODE S32
MSD_UAS_Exchange( struct USBBase *usbbase, struct MSDDevice *msddev, U8 lun,
	struct DoBulkStruct *dbs, struct MSDUASResult *result )
{
	struct USB2_EPResource *endpoint;

	U8 command[32];
	U8 status[512];
	U32 actual;
	U32 sense;
	U16 tag;
	S32 received;
	S32 read;

	read = ( ( dbs->dbs_Flags & DOBULKF_DIR_MASK ) == DOBULKF_DIR_IN );
	actual = 0;
	result->USBError = 0;
	result->Status = 0;
	result->SenseLength = 0;

	if ( ( msddev->msddev_RecoveryRequired ) || ( msddev->msddev_Detached ) )
	{
		return ( FALSE );
	}

	tag = ++msddev->msddev_UASTag;

	if ( ! tag )
	{
		tag = ++msddev->msddev_UASTag;
	}

	MEM_SET( command, 0, sizeof( command ) );

	command[0] = UAS_COMMAND;
	command[2] = tag >> 8;
	command[3] = tag;
	command[9] = lun;

	MEM_COPY( dbs->cmd, command + 16, dbs->dbs_Command_Length );

	if ( Transfer( usbbase, msddev->msddev_UASCommand, FALSE, command, sizeof( command ), &result->USBError ) < 0 )
	{
		goto failed;
	}

	if ( dbs->dbs_Result )
	{
		dbs->dbs_Result->CommandSent = TRUE;
	}

	received = ReadStatus( usbbase, msddev, status, sizeof( status ), tag, &result->USBError );

	if ( ( received == 4 ) && ( dbs->dbs_Data_Length ) &&
		( status[0] == ( read ? UAS_READ_READY : UAS_WRITE_READY ) ) )
	{
		endpoint = read ? msddev->msddev_Res_Bulk_In : msddev->msddev_Res_Bulk_Out;

		received = Transfer( usbbase, endpoint, read, dbs->dbs_Data, dbs->dbs_Data_Length, &result->USBError );

		if ( received < 0 )
		{
			goto failed;
		}

		actual = received;

		received = ReadStatus( usbbase, msddev, status, sizeof( status ), tag, &result->USBError );
	}

	if ( ( received < 16 ) || ( status[0] != UAS_STATUS ) )
	{
		goto failed;
	}

	sense = ( (U32) status[14] << 8 ) | status[15];

	if ( ( sense > (U32) received - 16 ) || ( sense > sizeof( result->Sense ) ) )
	{
		goto failed;
	}

	if ( ( status[6] ) && ( sense ) )
	{
		MEM_COPY( status + 16, result->Sense, sense );

		result->SenseLength = sense;
	}

	result->Status = status[6];
	dbs->dbs_Data_Actual = actual;

	return ( TRUE );

failed:
	// An outstanding task may still complete. Never reuse this transport after a wire error.
	msddev->msddev_RecoveryRequired = TRUE;

	MSDDEBUG( "MSD: UAS transport error for tag %lu, reconnect device\n", (U32) tag );

	return ( FALSE );
}

// --

SEC_CODE S32
MSD_UAS_Transfer( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkStruct *dbs )
{
	struct MSDDevice *msddev;
	struct MSDUASResult result;

	U32 actual;
	S32 read;

	msddev = msddisk->msddisk_MSDDev;
	read = ( ( dbs->dbs_Flags & DOBULKF_DIR_MASK ) == DOBULKF_DIR_IN );

	if ( msddev->msddev_RecoveryRequired )
	{
		return ( FALSE );
	}

	if ( ( dbs->cmd[0] == 0x03 ) && ( read ) && ( dbs->dbs_Data_Length ) && ( msddisk->msddisk_UASSenseLength ) )
	{
		actual = MIN( dbs->dbs_Data_Length, msddisk->msddisk_UASSenseLength );

		MEM_COPY( msddisk->msddisk_UASSense, dbs->dbs_Data, actual );

		msddisk->msddisk_UASSenseLength = 0;

		Complete( dbs, actual, MSDCSW_Status_CmdPassed );

		return ( TRUE );
	}

	msddisk->msddisk_UASSenseLength = 0;

	if ( ! MSD_UAS_Exchange( usbbase, msddev, msddisk->msddisk_Lun, dbs, &result ) )
	{
		if ( result.USBError == USB2Err_Device_Detached )
		{
			MSD_Disk_Detach( usbbase, msddisk );
		}

		return ( FALSE );
	}

	if ( result.SenseLength )
	{
		MEM_COPY( result.Sense, msddisk->msddisk_UASSense, result.SenseLength );

		msddisk->msddisk_UASSenseLength = result.SenseLength;
	}

	actual = dbs->dbs_Data_Actual;

	Complete( dbs, actual, result.Status ? MSDCSW_Status_CmdFailed : MSDCSW_Status_CmdPassed );

	return ( ( ! result.Status ) && ( ( actual == dbs->dbs_Data_Length ) || ( ( read ) && ( dbs->dbs_Flags & DOBULKF_SHORT_OK ) ) ) );
}

#endif

// --
