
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
ReadCompletion( struct USBBase *usbbase, struct MSDDisk *msddisk, U8 *status, U32 timeout )
{
	struct USB2_IORequest *ioreq;

	S32 error;

	ioreq = msddisk->msddisk_MSDDev->msddev_Res_CBIStatus->IORequests[0];
	ioreq->io_Command = CMD_READ;
	ioreq->io_Data = status;
	ioreq->io_Length = 2;
	ioreq->io_SetupData = NULL;
	ioreq->io_SetupLength = 0;
	ioreq->io_AllowShortPackets = TRUE;
	ioreq->io_TimeOut = timeout;

	MSD_TransferIO( usbbase, msddisk->msddisk_MSDDev, ioreq );

	ioreq->io_Data = NULL;
	error = ioreq->io_Error;

	if ( error == USB2Err_Device_Detached )
	{
		MSD_Disk_Detach( usbbase, msddisk );
	}

	if ( ( ! error ) && ( ioreq->io_Actual != 2 ) )
	{
		return ( USB2Err_Host_RuntPacket );
	}

	return ( error );
}

// --

SEC_CODE static S32
Recover( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	struct MSDDevice *msddev;

	U8 cdb[MSD_UFI_CDB_SIZE];
	U8 status[2];
	S32 cleared_in;
	S32 cleared_out;
	S32 error;

	msddev = msddisk->msddisk_MSDDev;
	msddev->msddev_RecoveryRequired = TRUE;

	if ( msddev->msddev_Detached )
	{
		return ( FALSE );
	}

	MEM_SET( cdb, 0xff, sizeof( cdb ) );

	cdb[0] = 0x1d;
	cdb[1] = 0x04;

	if ( MSD_UFI_SendADSC( usbbase, msddisk, cdb ) )
	{
		return ( FALSE );
	}

	error = ReadCompletion( usbbase, msddisk, status, MSD_UFI_TIMEOUT );

	if ( ( error == USB2Err_Host_Stall ) && ( ENDPOINTRES_DESTALL( msddev->msddev_Res_CBIStatus ) ) )
	{
		error = ReadCompletion( usbbase, msddisk, status, MSD_UFI_TIMEOUT );
	}

	if ( ( error ) || ( ( status[0] != 0 ) && ( status[0] != 0x29 ) ) || ( status[1] ) )
	{
		return ( FALSE );
	}

	cleared_in = ENDPOINTRES_DESTALL( msddev->msddev_Res_Bulk_In );

	cleared_out = ENDPOINTRES_DESTALL( msddev->msddev_Res_Bulk_Out );

	if ( ( ! cleared_in ) || ( ! cleared_out ) || ( ! ENDPOINTRES_DESTALL( msddev->msddev_Res_CBIStatus ) ) )
	{
		return ( FALSE );
	}

	msddev->msddev_CBINeedsSense = status[0] == 0x29;
	msddev->msddev_RecoveryRequired = FALSE;

	return ( TRUE );
}

// --

SEC_CODE static S32
TransferCommand( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkStruct *dbs )
{
	struct MSDDevice *msddev;
	struct DoBulkResult *result;
	struct USB2_EPResource *epr;
	enum PhaseStat phase;

	U8 cdb[MSD_UFI_CDB_SIZE];
	U8 status[2];
	U32 actual;
	S32 error;
	S32 read;
	S32 failed;

	msddev = msddisk->msddisk_MSDDev;
	result = dbs->dbs_Result;
	read = ( dbs->dbs_Flags & DOBULKF_DIR_MASK ) == DOBULKF_DIR_IN;
	phase = PS_Okay;
	actual = 0;

	MEM_SET( cdb, 0, sizeof( cdb ) );

	MEM_COPY( dbs->cmd, cdb, dbs->dbs_Command_Length );

	error = MSD_UFI_SendADSC( usbbase, msddisk, cdb );

	if ( error == USB2Err_Host_Stall )
	{
		failed = TRUE;
	}
	else
	{
		if ( ( error ) || ( msddev->msddev_Detached ) )
		{
			goto recover;
		}

		if ( result )
		{
			result->CommandSent = TRUE;
		}

		if ( dbs->dbs_Data_Length )
		{
			phase = MSD_Bulk_Cmd_Data( usbbase, msddisk, dbs );

			if ( ( phase == PS_Error ) || ( msddev->msddev_Detached ) ||
				( dbs->dbs_Data_Actual > dbs->dbs_Data_Length ) )
			{
				goto recover;
			}
		}

		if ( ReadCompletion( usbbase, msddisk, status, ( cdb[0] == 0x04 ) ? MSD_UFI_FORMAT_TIMEOUT : MSD_UFI_TIMEOUT ) )
		{
			goto recover;
		}

		// UFI preserves prior sense across INQUIRY and REQUEST SENSE.
		failed = ( phase == PS_Stall ) || ( ( cdb[0] != 0x03 ) && ( cdb[0] != 0x12 ) &&
			( ( status[0] ) || ( status[1] ) ) && ( ( status[0] != 0x17 ) || ( status[1] != 1 ) ) &&
			( ( status[0] != 0x18 ) || ( status[1] ) ) );

		if ( ( cdb[0] != 0x03 ) && ( cdb[0] != 0x12 ) &&
			( ( ( ! status[1] ) && ( ( status[0] == 0x28 ) || ( status[0] == 0x3a ) ) ) ||
			  ( ( status[0] == 0x2a ) && ( status[1] == 9 ) ) ) )
		{
			MSD_Disk_MediaLost( usbbase, msddisk );

			if ( result )
			{
				result->MediaChanged = TRUE;
			}
		}

		if ( ( failed ) && ( dbs->dbs_Data_Length ) && ( phase != PS_Stall ) )
		{
			epr = read ? msddev->msddev_Res_Bulk_In : msddev->msddev_Res_Bulk_Out;

			if ( ! ENDPOINTRES_DESTALL( epr ) )
			{
				goto recover;
			}
		}
	}

	if ( failed )
	{
		msddev->msddev_CBINeedsSense = TRUE;
	}
	else
	{
		actual = dbs->dbs_Data_Actual;

		if ( ( cdb[0] == 0x03 ) && ( actual >= 14 ) &&
			( ( ( (U8 *)dbs->dbs_Data )[0] & 0x7e ) == 0x70 ) )
		{
			msddev->msddev_CBINeedsSense = FALSE;
		}
	}

	if ( result )
	{
		result->csw_Valid = TRUE;
		result->csw_Status = failed ? MSDCSW_Status_CmdFailed : MSDCSW_Status_CmdPassed;
		result->csw_DataActual = actual;
		result->csw_DataResidue = dbs->dbs_Data_Length - actual;
	}

	return ( ( ! failed ) && ( ( actual == dbs->dbs_Data_Length ) ||
		( ( read ) && ( dbs->dbs_Flags & DOBULKF_SHORT_OK ) ) ) );

recover:
	if ( msddev->msddev_AbortActive )
	{
		// The next command must recover before the cancellation gate permits ADSC.
		msddev->msddev_RecoveryRequired = TRUE;
	}
	else if ( ! msddev->msddev_Detached )
	{
		MSDDEBUG( "MSD: UFI CBI recovery after SCSI $%02lx\n", (U32) cdb[0] );

		Recover( usbbase, msddisk );
	}

	return ( FALSE );
}

// --

SEC_CODE S32
MSD_CBI_Transfer( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkStruct *dbs )
{
	struct MSDDevice *msddev;
	struct DoBulkStruct sense;

	U8 buffer[MSD_UFI_SENSE_SIZE];

	msddev = msddisk->msddisk_MSDDev;

	if ( ! MSD_UFI_SupportedCommand( msddisk, dbs ) )
	{
		return ( FALSE );
	}

	if ( ( msddev->msddev_RecoveryRequired ) && ( ! Recover( usbbase, msddisk ) ) )
	{
		return ( FALSE );
	}

	if ( ( msddev->msddev_CBINeedsSense ) && ( dbs->cmd[0] != 0x03 ) )
	{
		MEM_SET( &sense, 0, sizeof( sense ) );

		sense.dbs_Flags = DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
		sense.dbs_Command_Length = 6;
		sense.dbs_Data = buffer;
		sense.dbs_Data_Length = sizeof( buffer );
		sense.cmd[0] = 0x03;
		sense.cmd[4] = sizeof( buffer );

		if ( ( ! TransferCommand( usbbase, msddisk, &sense ) ) || ( msddev->msddev_CBINeedsSense ) )
		{
			return ( FALSE );
		}

		if ( MSD_Disk_ApplySense( usbbase, msddisk, buffer, sense.dbs_Data_Actual ) == TDERR_DiskChanged )
		{
			if ( dbs->dbs_Result )
			{
				dbs->dbs_Result->MediaChanged = TRUE;
			}

			return ( FALSE );
		}
	}

	return ( TransferCommand( usbbase, msddisk, dbs ) );
}

// --
