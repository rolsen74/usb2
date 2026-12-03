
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

SEC_CODE static enum PhaseStat
CommandPhase( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkStruct *dbs )
{
	struct MSDDevice *msddev;
	enum PhaseStat phase;

	U8 cdb[MSD_UFI_CDB_SIZE];
	S32 error;

	msddev = msddisk->msddisk_MSDDev;

	MEM_SET( cdb, 0, sizeof( cdb ) );

	MEM_COPY( dbs->cmd, cdb, dbs->dbs_Command_Length );

	error = MSD_UFI_SendADSC( usbbase, msddisk, cdb );

	if ( error == USB2Err_Host_Stall )
	{
		return ( PS_Stall );
	}

	if ( ( error ) || ( msddev->msddev_Detached ) )
	{
		return ( PS_Error );
	}

	if ( dbs->dbs_Result )
	{
		dbs->dbs_Result->CommandSent = TRUE;
	}

	if ( ! dbs->dbs_Data_Length )
	{
		return ( PS_Okay );
	}

	phase = MSD_Bulk_Cmd_Data( usbbase, msddisk, dbs );

	if ( ( msddev->msddev_Detached ) || ( dbs->dbs_Data_Actual > dbs->dbs_Data_Length ) ||
		( ( phase == PS_Okay ) && ( dbs->dbs_Data_Actual < dbs->dbs_Data_Length ) &&
		  ( ( dbs->dbs_Flags & DOBULKF_DIR_MASK ) == DOBULKF_DIR_OUT ) ) )
	{
		return ( PS_Error );
	}

	return ( phase );
}

// --

SEC_CODE static S32
MediaChanged( const U8 *sense )
{
	U8 key;

	key = sense[2] & 15;

	return ( ( ( key == 2 ) && ( sense[12] == 0x3a ) ) ||
		( ( key == 6 ) && ( ( sense[12] == 0x28 ) || ( ( sense[12] == 0x2a ) && ( sense[13] == 9 ) ) ) ) );
}

// --

SEC_CODE static S32
SensePassed( const U8 *sense )
{
	U8 key;

	key = sense[2] & 15;

	return ( ( key == 1 ) || ( ( ! key ) && ( ! sense[12] ) && ( ! sense[13] ) ) );
}

// --

SEC_CODE static S32
ReadSense( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkResult *result, U32 timeout )
{
	struct MSDDevice *msddev;
	struct DoBulkStruct request;
	struct DoBulkResult reply;
	enum PhaseStat phase;

	U8 *sense;

	msddev = msddisk->msddisk_MSDDev;
	msddev->msddev_CBSenseValid = FALSE;
	sense = msddev->msddev_CBSense;

	MEM_SET( &request, 0, sizeof( request ) );

	MEM_SET( &reply, 0, sizeof( reply ) );

	request.dbs_Result = &reply;
	request.dbs_Flags = DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
	request.dbs_Command_Length = 6;
	request.dbs_Data_Timeout = timeout;
	request.dbs_Data = sense;
	request.dbs_Data_Length = MSD_UFI_SENSE_SIZE;
	request.cmd[0] = 0x03;
	request.cmd[4] = MSD_UFI_SENSE_SIZE;

	phase = CommandPhase( usbbase, msddisk, &request );

	if ( ( phase == PS_Stall ) && ( reply.CommandSent ) && ( ! request.dbs_Data_Actual ) )
	{
		// The cleared halt can belong to the preceding command.
		phase = MSD_Bulk_Cmd_Data( usbbase, msddisk, &request );
	}

	if ( ( phase != PS_Okay ) ||
		( request.dbs_Data_Actual != MSD_UFI_SENSE_SIZE ) || ( ( sense[0] & 0x7f ) != 0x70 ) ||
		( sense[7] != MSD_UFI_SENSE_SIZE - 8 ) )
	{
		return ( FALSE );
	}

	msddev->msddev_CBSenseValid = TRUE;

	if ( MediaChanged( sense ) )
	{
		MSD_Disk_ApplySense( usbbase, msddisk, sense, MSD_UFI_SENSE_SIZE );

		if ( result )
		{
			result->MediaChanged = TRUE;
		}
	}

	return ( TRUE );
}

// --

SEC_CODE static S32
Recover( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkResult *result )
{
	struct MSDDevice *msddev;

	U8 cdb[MSD_UFI_CDB_SIZE];
	const U8 *sense;
	U8 key;
	S32 cleared_in;
	S32 cleared_out;

	msddev = msddisk->msddisk_MSDDev;
	msddev->msddev_RecoveryRequired = TRUE;
	msddev->msddev_CBSenseValid = FALSE;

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

	cleared_in = ENDPOINTRES_DESTALL( msddev->msddev_Res_Bulk_In );

	cleared_out = ENDPOINTRES_DESTALL( msddev->msddev_Res_Bulk_Out );

	if ( ( ! cleared_in ) || ( ! cleared_out ) || ( ! ReadSense( usbbase, msddisk, result, MSD_UFI_TIMEOUT ) ) )
	{
		return ( FALSE );
	}

	sense = msddev->msddev_CBSense;
	key = sense[2] & 15;

	if ( ( ! SensePassed( sense ) ) && ( ! ( ( key == 6 ) && ( sense[12] == 0x29 ) ) ) &&
		( ! MediaChanged( sense ) ) )
	{
		return ( FALSE );
	}

	msddev->msddev_RecoveryRequired = FALSE;

	return ( TRUE );
}

// --

SEC_CODE static S32
Complete( struct DoBulkStruct *dbs, S32 passed )
{
	struct DoBulkResult *result;

	U32 actual;

	result = dbs->dbs_Result;
	actual = passed ? dbs->dbs_Data_Actual : 0;

	if ( result )
	{
		result->csw_Valid = TRUE;
		result->csw_Status = passed ? MSDCSW_Status_CmdPassed : MSDCSW_Status_CmdFailed;
		result->csw_DataActual = actual;
		result->csw_DataResidue = dbs->dbs_Data_Length - actual;
	}

	return ( ( passed ) && ( ( actual == dbs->dbs_Data_Length ) ||
		( ( ( dbs->dbs_Flags & DOBULKF_DIR_MASK ) == DOBULKF_DIR_IN ) && ( dbs->dbs_Flags & DOBULKF_SHORT_OK ) ) ) );
}

// --

SEC_CODE S32
MSD_CB_Transfer( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DoBulkStruct *dbs )
{
	struct MSDDevice *msddev;
	struct DoBulkResult *result;
	struct USB2_EPResource *epr;
	enum PhaseStat phase;

	U8 opcode;
	S32 passed;

	msddev = msddisk->msddisk_MSDDev;
	result = dbs->dbs_Result;
	opcode = dbs->cmd[0];

	if ( ! MSD_UFI_SupportedCommand( msddisk, dbs ) )
	{
		return ( FALSE );
	}

	if ( msddev->msddev_RecoveryRequired )
	{
		if ( ! Recover( usbbase, msddisk, result ) )
		{
			return ( FALSE );
		}

		if ( ( opcode != 0x03 ) && ( opcode != 0x12 ) && ( MediaChanged( msddev->msddev_CBSense ) ) )
		{
			return ( FALSE );
		}
	}

	if ( opcode == 0x03 )
	{
		if ( ( ! msddev->msddev_CBSenseValid ) && ( ! ReadSense( usbbase, msddisk, result, MSD_UFI_TIMEOUT ) ) )
		{
			goto recover;
		}

		// Internal completion already consumed this command's sense on the wire.
		dbs->dbs_Data_Actual = MIN( dbs->dbs_Data_Length, MSD_UFI_SENSE_SIZE );

		if ( dbs->dbs_Data_Actual )
		{
			MEM_COPY( msddev->msddev_CBSense, dbs->dbs_Data, dbs->dbs_Data_Actual );
		}

		if ( result )
		{
			result->CommandSent = TRUE;
		}

		return ( Complete( dbs, TRUE ) );
	}

	phase = CommandPhase( usbbase, msddisk, dbs );

	if ( phase == PS_Error )
	{
		goto recover;
	}

	// INQUIRY reports transport success and preserves the previous command's sense.
	if ( opcode == 0x12 )
	{
		return ( Complete( dbs, ( phase == PS_Okay ) && ( dbs->dbs_Data_Actual >= MIN( dbs->dbs_Data_Length, 2U ) ) ) );
	}

	if ( ! ReadSense( usbbase, msddisk, result, ( opcode == 0x04 ) ? MSD_UFI_FORMAT_TIMEOUT : MSD_UFI_TIMEOUT ) )
	{
		goto recover;
	}

	passed = ( phase == PS_Okay ) && ( SensePassed( msddev->msddev_CBSense ) );

	if ( ( ! passed ) && ( phase == PS_Okay ) && ( dbs->dbs_Data_Length ) )
	{
		epr = ( ( dbs->dbs_Flags & DOBULKF_DIR_MASK ) == DOBULKF_DIR_IN ) ?
			msddev->msddev_Res_Bulk_In : msddev->msddev_Res_Bulk_Out;

		if ( ! ENDPOINTRES_DESTALL( epr ) )
		{
			goto recover;
		}
	}

	return ( Complete( dbs, passed ) );

recover:
	if ( msddev->msddev_AbortActive )
	{
		// The next command must recover before the cancellation gate permits ADSC.
		msddev->msddev_RecoveryRequired = TRUE;
	}
	else if ( ! msddev->msddev_Detached )
	{
		MSDDEBUG( "MSD: UFI CB recovery after SCSI $%02lx\n", (U32) opcode );

		Recover( usbbase, msddisk, result );
	}

	return ( FALSE );
}

// --
