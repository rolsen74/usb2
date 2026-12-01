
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

#define CBI_CDB_SIZE 12
#define CBI_TIMEOUT 5000000

// --

SEC_CODE static S32
SendADSC( struct USBBase *usbbase, struct MSDDisk *msddisk, U8 *cdb )
{
	struct MSDDevice *msddev;
	struct USB2_EPResource *epr;
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *setup;

	S32 error;

	msddev = msddisk->msddisk_MSDDev;
	epr = msddev->msddev_Res_Control;
	setup = epr->SetupData;
	ioreq = epr->IORequests[0];
	setup->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = 0;
	setup->Value = LE_SWAP16( 0 );
	setup->Index = LE_SWAP16( msddev->msddev_InterfaceNr );
	setup->Length = LE_SWAP16( CBI_CDB_SIZE );
	ioreq->io_Command = CMD_WRITE;
	ioreq->io_Data = cdb;
	ioreq->io_Length = CBI_CDB_SIZE;
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( *setup );
	ioreq->io_AllowShortPackets = FALSE;
	ioreq->io_TimeOut = CBI_TIMEOUT;

	IO_DO( ioreq );

	ioreq->io_Data = NULL;
	error = ioreq->io_Error;

	if ( error == USB2Err_Device_Detached )
	{
		MSD_Disk_Detach( usbbase, msddisk );
	}

	if ( ( ! error ) && ( ioreq->io_Actual != CBI_CDB_SIZE ) )
	{
		return ( USB2Err_Host_RuntPacket );
	}

	return ( error );
}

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

	IO_DO( ioreq );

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

	U8 cdb[CBI_CDB_SIZE];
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

	if ( SendADSC( usbbase, msddisk, cdb ) )
	{
		return ( FALSE );
	}

	error = ReadCompletion( usbbase, msddisk, status, CBI_TIMEOUT );

	if ( ( error == USB2Err_Host_Stall ) && ( ENDPOINTRES_DESTALL( msddev->msddev_Res_CBIStatus ) ) )
	{
		error = ReadCompletion( usbbase, msddisk, status, CBI_TIMEOUT );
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

	U8 cdb[CBI_CDB_SIZE];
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

	error = SendADSC( usbbase, msddisk, cdb );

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

		if ( ReadCompletion( usbbase, msddisk, status, CBI_TIMEOUT ) )
		{
			goto recover;
		}

		// UFI preserves prior sense across INQUIRY and REQUEST SENSE.
		failed = ( phase == PS_Stall ) || ( ( cdb[0] != 0x03 ) && ( cdb[0] != 0x12 ) &&
			( ( status[0] ) || ( status[1] ) ) && ( ( status[0] != 0x17 ) || ( status[1] != 1 ) ) &&
			( ( status[0] != 0x18 ) || ( status[1] ) ) );

		if ( ( cdb[0] != 0x03 ) && ( cdb[0] != 0x12 ) && ( ! status[1] ) &&
			( ( status[0] == 0x28 ) || ( status[0] == 0x3a ) ) )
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
	if ( ! msddev->msddev_Detached )
	{
		MSDDEBUG( "MSD: UFI CBI recovery after SCSI $%02lx\n", (U32) cdb[0] );

		Recover( usbbase, msddisk );
	}

	return ( FALSE );
}

// --

SEC_CODE static S32
SupportedCommand( const struct MSDDisk *msddisk, const struct DoBulkStruct *dbs )
{
	const U8 *cdb;
	U64 bytes;
	U32 length;
	U32 direction;
	U32 idx;
	S32 blocks;

	cdb = dbs->cmd;
	blocks = FALSE;

	switch( cdb[0] )
	{
		case 0x00: // TEST UNIT READY
		case 0x1b: // START STOP UNIT
		case 0x1e: // PREVENT ALLOW MEDIUM REMOVAL
			length = 6;
			direction = DOBULKF_DIR_OUT;
			bytes = 0;
			break;

		case 0x03: // REQUEST SENSE
		case 0x12: // INQUIRY
			if ( ( cdb[1] ) || ( cdb[2] ) || ( cdb[3] ) )
			{
				return ( FALSE );
			}

			length = 6;
			direction = DOBULKF_DIR_IN;
			bytes = cdb[4];
			break;

		case 0x23: // READ FORMAT CAPACITIES
		case 0x5a: // MODE SENSE(10)
			length = 10;
			direction = DOBULKF_DIR_IN;
			bytes = ( (U32) cdb[7] << 8 ) | cdb[8];
			break;

		case 0x25: // READ CAPACITY
			length = 10;
			direction = DOBULKF_DIR_IN;
			bytes = 8;
			break;

		case 0x28: // READ(10)
		case 0x2a: // WRITE(10)
			length = 10;
			direction = cdb[0] == 0x28 ? DOBULKF_DIR_IN : DOBULKF_DIR_OUT;
			bytes = ( (U32) cdb[7] << 8 ) | cdb[8];
			blocks = TRUE;
			break;

		case 0xa8: // READ(12)
		case 0xaa: // WRITE(12)
			length = CBI_CDB_SIZE;
			direction = cdb[0] == 0xa8 ? DOBULKF_DIR_IN : DOBULKF_DIR_OUT;
			bytes = ( (U32) cdb[6] << 24 ) | ( (U32) cdb[7] << 16 ) | ( (U32) cdb[8] << 8 ) | cdb[9];
			blocks = TRUE;
			break;

		default:
			return ( FALSE );
	}

	if ( ( blocks ) && ( bytes ) )
	{
		if ( ! msddisk->msddisk_Block_Size )
		{
			return ( FALSE );
		}

		bytes *= msddisk->msddisk_Block_Size;
	}

	if ( ( ( dbs->dbs_Command_Length != length ) && ( dbs->dbs_Command_Length != CBI_CDB_SIZE ) ) ||
		( cdb[1] & 0xe0 ) || ( bytes != dbs->dbs_Data_Length ) ||
		( ( bytes ) && ( ( dbs->dbs_Flags & DOBULKF_DIR_MASK ) != direction ) ) )
	{
		return ( FALSE );
	}

	for ( idx = length; idx < dbs->dbs_Command_Length; idx++ )
	{
		if ( cdb[idx] )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

SEC_CODE S32
MSD_CBI_Transfer( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkStruct *dbs )
{
	struct MSDDevice *msddev;
	struct DoBulkStruct sense;

	U8 buffer[18];

	msddev = msddisk->msddisk_MSDDev;

	if ( ! SupportedCommand( msddisk, dbs ) )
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
