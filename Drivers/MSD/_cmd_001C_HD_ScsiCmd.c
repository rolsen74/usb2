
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
#if 1

struct __scsi_intern
{
	U8 cmd[16];
};

// --

SEC_CODE static S32
ReadOnlySCSI( const struct MSDDisk *disk, const struct SCSICmd *scsi )
{
	if ( ( scsi->scsi_Length ) && ( ! ( scsi->scsi_Flags & SCSIF_READ ) ) )
	{
		return ( FALSE );
	}

	switch ( scsi->scsi_Command[0] )
	{
		case 0x00: // TEST UNIT READY
		case 0x03: // REQUEST SENSE
		case 0x08: // READ(6)
		case 0x12: // INQUIRY
		case 0x1a: // MODE SENSE(6)
		case 0x1b: // START STOP UNIT
		case 0x1e: // PREVENT ALLOW MEDIUM REMOVAL
		case 0x23: // READ FORMAT CAPACITIES
		case 0x25: // READ CAPACITY(10)
		case 0x28: // READ(10)
		case 0x5a: // MODE SENSE(10)
		case 0x88: // READ(16)
		case 0xa0: // REPORT LUNS
		case 0xa8: // READ(12)
			return ( TRUE );

		case 0x42: // READ SUB-CHANNEL
		case 0x43: // READ TOC
		case 0x44: // READ HEADER
		case 0x45: // PLAY AUDIO(10)
		case 0x46: // GET CONFIGURATION
		case 0x47: // PLAY AUDIO MSF
		case 0x4a: // GET EVENT STATUS NOTIFICATION
		case 0x4b: // PAUSE/RESUME
		case 0x4e: // STOP PLAY/SCAN
		case 0x51: // READ DISC INFORMATION
		case 0x52: // READ TRACK INFORMATION
		case 0xa5: // PLAY AUDIO(12)
		case 0xb9: // READ CD MSF
		case 0xbd: // MECHANISM STATUS
		case 0xbe: // READ CD
			return ( MSD_IsOptical( disk ) );

		case 0x2f: // VERIFY(10)
		case 0x8f: // VERIFY(16)
		case 0xaf: // VERIFY(12)
			return ( ( scsi->scsi_CmdLength >= 2 ) && ( ! ( scsi->scsi_Command[1] & 6 ) ) );

		case 0x9e: // SERVICE ACTION IN(16), READ CAPACITY(16)
			return ( ( scsi->scsi_CmdLength == 16 ) && ( scsi->scsi_Command[1] == 0x10 ) );
	}

	return ( FALSE );
}

// --

SEC_CODE S32
MSD_SCSI_MediaCommand( const struct IOStdReq *ioreq )
{
	const struct SCSICmd *scsi;

	scsi = ioreq->io_Data;

	if ( ( ! scsi ) || ( ioreq->io_Length < sizeof( *scsi ) ) ||
		( ! scsi->scsi_Command ) || ( ! scsi->scsi_CmdLength ) || ( scsi->scsi_CmdLength > 16 ) )
	{
		return ( TRUE );
	}

	if ( ! ReadOnlySCSI( (PTR) ioreq->io_Unit, scsi ) )
	{
		return ( TRUE );
	}

	switch ( scsi->scsi_Command[0] )
	{
		case 0x1b: // START STOP UNIT
		case 0x1e: // PREVENT ALLOW MEDIUM REMOVAL
		case 0x45: // PLAY AUDIO(10)
		case 0x47: // PLAY AUDIO MSF
		case 0x4b: // PAUSE/RESUME
		case 0x4e: // STOP PLAY/SCAN
		case 0xa5: // PLAY AUDIO(12)
			return ( TRUE );
	}

	return ( FALSE );
}

// --

SEC_CODE static void
ObserveCapacity( struct USBBase *usbbase, struct MSDDisk *disk, const struct SCSICmd *scsi )
{
	const U8 *cdb;
	const U8 *data;

	U64 last;
	U32 size;
	U32 bytes;
	U32 index;

	cdb = scsi->scsi_Command;
	data = (PTR) scsi->scsi_Data;
	bytes = 0;

	if ( ( cdb[0] == 0x25 ) && ( scsi->scsi_CmdLength == 10 ) && ( ! cdb[8] ) )
	{
		bytes = 4;
	}
	else if ( ( cdb[0] == 0x9e ) && ( scsi->scsi_CmdLength == 16 ) &&
		( cdb[1] == 0x10 ) && ( ! cdb[14] ) )
	{
		bytes = 8;
	}

	if ( ( ! bytes ) || ( ! ( scsi->scsi_Flags & SCSIF_READ ) ) ||
		( scsi->scsi_Actual < bytes + 4 ) || ( ! disk->msddisk_Block_Size ) )
	{
		return;
	}

	last = 0;

	for ( index = 0; index < bytes; index++ )
	{
		last = ( last << 8 ) | data[index];
	}

	if ( ( last == ~(U64) 0 ) || ( ( bytes == 4 ) && ( last == 0xffffffffU ) ) )
	{
		return;
	}

	size = ( (U32) data[bytes] << 24 ) | ( (U32) data[bytes + 1] << 16 ) |
		( (U32) data[bytes + 2] << 8 ) | data[bytes + 3];

	if ( ( last + 1 != disk->msddisk_TotalBlocks ) || ( size != disk->msddisk_Block_Size ) )
	{
		MSD_Disk_MediaLost( usbbase, disk );
	}
}

// --

SEC_CODE void __HDSCSI_Default( struct USBBase *usbbase, struct IOStdReq *ioreq, struct __scsi_intern *si UNUSED )
{
struct DoBulkStruct dbs;
struct DoBulkResult sbr;	// ReqSense Result
struct DoBulkResult dbr;	// Scsi Result
struct MSDDisk *msddisk;
struct SCSICmd *scsi;
U32 flags;
U32 want;
S32 sense_pending;
U8 sense[255];
S32 stat;

	TASK_NAME_ENTER( "MSD : HD_ScsiCmd : Default" );
	USBERROR( "MSD : HD_ScsiCmd : Default" );

	scsi	= ioreq->io_Data;
	msddisk = (PTR) ioreq->io_Unit;


	// --
	// Map to DoBulk flags

	flags = 0;

	if (( scsi->scsi_Data ) && ( scsi->scsi_Length )) 
	{
		if ( scsi->scsi_Flags & SCSIF_READ ) 
		{
			flags |= DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
		} 
		else 
		{
			flags |= DOBULKF_DIR_OUT;
		}
	}

	scsi->scsi_Actual		= 0;
	scsi->scsi_CmdActual	= 0;
	scsi->scsi_SenseActual	= 0;
	scsi->scsi_Status		= 0x00;

	// --
	MEM_SET( & dbs, 0, sizeof( dbs ));
	MEM_COPY( scsi->scsi_Command, & dbs.cmd, scsi->scsi_CmdLength );
	dbs.dbs_Flags			= flags;
	dbs.dbs_Result			= & dbr;
	dbs.dbs_Command_Length	= scsi->scsi_CmdLength;
	dbs.dbs_Data			= scsi->scsi_Data;
	dbs.dbs_Data_Length		= scsi->scsi_Length;

	sense_pending = msddisk->msddisk_RawSensePending;

	stat = MSD_Disk_DoBulk( usbbase, msddisk, & dbs );

//	stat = MSD_Disk_DoBulk( usbbase, msddisk, & dbr, si->cmd, scsi->scsi_CmdLength, scsi->scsi_Data, scsi->scsi_Length, flags );

	scsi->scsi_CmdActual = dbr.CommandSent ? scsi->scsi_CmdLength : 0;

	if ( ( sense_pending ) && ( dbs.cmd[0] == 0x03 ) )
	{
		U8 key;
		U8 asc;
		U8 ascq;

		if ( ( ! stat ) || ( ! ( scsi->scsi_Flags & SCSIF_READ ) ) ||
			( ! MSD_SCSI_DecodeSense( (PTR) scsi->scsi_Data, dbr.csw_DataActual, &key, &asc, &ascq ) ) )
		{
			MSD_Disk_MediaLost( usbbase, msddisk );
		}
	}

	if ( ! dbr.csw_Valid )
	{
		ioreq->io_Error = ( ( dbr.MediaChanged ) || ( msddisk->msddisk_MSDDev->msddev_Detached ) ) ?
			TDERR_DiskChanged : HFERR_Phase;

		goto bailout;
	}

	scsi->scsi_Actual = dbr.csw_DataActual;
	ioreq->io_Actual = dbr.csw_DataActual;

	if ( stat )
	{
		if ( ( dbs.cmd[0] == SCSI_DA_READ_CAPACITY ) && ( scsi->scsi_CmdLength == 10 ) &&
			( ! dbs.cmd[8] ) && ( scsi->scsi_Actual >= 8 ) && ( scsi->scsi_Flags & SCSIF_READ ) &&
			( msddisk->msddisk_DeviceType == DG_DIRECT_ACCESS ) &&
			( msddisk->msddisk_MSDDev->msddev_Quirks & MSD_QUIRK_FIX_CAPACITY ) )
		{
			U8 *data;
			U32 blocks;

			data = (PTR) scsi->scsi_Data;
			blocks = ( (U32) data[0] << 24 ) | ( (U32) data[1] << 16 ) | ( (U32) data[2] << 8 ) | data[3];

			// Some bridges report the block count. Preserve the READ CAPACITY(16) sentinel.
			if ( ( blocks ) && ( blocks != 0xffffffffU ) )
			{
				blocks--;
				data[0] = blocks >> 24;
				data[1] = blocks >> 16;
				data[2] = blocks >> 8;
				data[3] = blocks;
			}
		}

		if ( ( dbs.cmd[0] == 0x03 ) && ( scsi->scsi_Flags & SCSIF_READ ) )
		{
			MSD_Disk_ApplySense( usbbase, msddisk, (PTR) scsi->scsi_Data, scsi->scsi_Actual );
		}
		else
		{
			ObserveCapacity( usbbase, msddisk, scsi );
		}

		goto bailout;
	}

	if ( dbr.csw_Status == MSDCSW_Status_CmdFailed )
	{
		scsi->scsi_Status = dbr.SCSIStatusValid ? dbr.SCSIStatus : 0x02;
		ioreq->io_Error = dbr.MediaChanged ? TDERR_DiskChanged : HFERR_BadStatus;

		if ( ( scsi->scsi_Status == 0x02 ) && ( msddisk->msddisk_MSDDev->msddev_Protocol == MSD_Protocol_Bulk ) )
		{
			msddisk->msddisk_RawSensePending = TRUE;
		}

		if ( ( scsi->scsi_Status == 0x02 ) && ( scsi->scsi_Flags & SCSIF_AUTOSENSE ) &&
			( scsi->scsi_SenseData ) && ( scsi->scsi_SenseLength >= 4 ) )
		{
			U8 key;
			U8 asc;
			U8 ascq;
			S32 received;

			want = ( ( scsi->scsi_Flags & SCSIF_OLDAUTOSENSE ) == SCSIF_OLDAUTOSENSE ) ?
				4 : MIN( scsi->scsi_SenseLength, sizeof( sense ) );
			sense_pending = msddisk->msddisk_RawSensePending;

			received = MSD_SCSI_RequestSense( usbbase, msddisk, &sbr, sense, MAX( want, 18 ) );

			if ( received )
			{
				scsi->scsi_SenseActual = MIN( sbr.csw_DataActual, want );

				MEM_COPY( sense, scsi->scsi_SenseData, scsi->scsi_SenseActual );

				if ( MSD_Disk_ApplySense( usbbase, msddisk, sense, sbr.csw_DataActual ) == TDERR_DiskChanged )
				{
					ioreq->io_Error = TDERR_DiskChanged;
				}
			}

			if ( ( sense_pending ) &&
				( ( ! received ) || ( ! MSD_SCSI_DecodeSense( sense, sbr.csw_DataActual, &key, &asc, &ascq ) ) ) )
			{
				MSD_Disk_MediaLost( usbbase, msddisk );

				ioreq->io_Error = TDERR_DiskChanged;
			}
		}
	}
	else
	{
		ioreq->io_Error = HFERR_Phase;
	}

	// --

bailout:

	TASK_NAME_LEAVE();
}

// --

SEC_CODE S32 MSD_Cmd_001C_HD_SCSICmd( struct USBBase *usbbase, struct MSDDevice *msddev, struct IOStdReq *ioreq )
{
struct __scsi_intern si;
struct MSDDisk *msddisk;
struct SCSICmd *scsi;
S32 reply;

	TASK_NAME_ENTER( "MSD : HD_ScsiCmd" );
	USBERROR( "MSD : _cmd_001C_HD_SCSICmd" );
	USBERROR( "MSD : io_Data .......... : %p", ioreq->io_Data );
	USBERROR( "MSD : io_Length ........ : %ld", ioreq->io_Length );

	reply = TRUE;
	ioreq->io_Actual = 0;
	scsi = ioreq->io_Data;
	msddisk = (PTR) ioreq->io_Unit;

	if ( ( ! scsi ) || ( ioreq->io_Length < sizeof( struct SCSICmd ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		goto bailout;
	}

	scsi->scsi_Actual = 0;
	scsi->scsi_CmdActual = 0;
	scsi->scsi_SenseActual = 0;
	scsi->scsi_Status = SCSI_GOOD;

	if ( ( ! msddisk ) || ( msddev->msddev_Detached ) )
	{
		ioreq->io_Error = TDERR_DiskChanged;

		goto bailout;
	}

	if ( ( ! scsi->scsi_CmdLength ) || ( scsi->scsi_CmdLength > sizeof( si.cmd ) ) ||
		( ! scsi->scsi_Command ) || ( ( scsi->scsi_Length ) && ( ! scsi->scsi_Data ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		goto bailout;
	}

	if ( ( msddev->msddev_SubClass != MSD_SubClass_SCSI ) && ( scsi->scsi_CmdLength > 12 ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		goto bailout;
	}

	if ( ( msddisk->msddisk_MountPolicy == USB2_STORAGE_READONLY ) && ( ! ReadOnlySCSI( msddisk, scsi ) ) )
	{
		ioreq->io_Error = TDERR_WriteProt;

		goto bailout;
	}

	// --

	MEM_SET( & si.cmd, 0, 16 );
	MEM_COPY( scsi->scsi_Command, & si.cmd, scsi->scsi_CmdLength );

	USBERROR( "MSD : scsi_Data ........ : %p",  scsi->scsi_Data );
	USBERROR( "MSD : scsi_Length ...... : %ld", scsi->scsi_Length );
	USBERROR( "MSD : scsi_SenseData ... : %p",  scsi->scsi_SenseData );
	USBERROR( "MSD : scsi_SenseLength . : %ld", scsi->scsi_SenseLength );
	USBERROR( "MSD : scsi_Flags ....... : %ld", scsi->scsi_Flags );
	USBERROR( "MSD : scsi_Command ..... : %p",  scsi->scsi_Command );
	USBERROR( "MSD : scsi_CmdLength ... : %ld", scsi->scsi_CmdLength );
	USBERROR( "MSD : cmd[0] ........... : $%02lx", (U32) si.cmd[0] );
	USBERROR( "MSD : cmd[1] ........... : $%02lx", (U32) si.cmd[1] );
	USBERROR( "MSD : cmd[2] ........... : $%02lx", (U32) si.cmd[2] );
	USBERROR( "MSD : cmd[3] ........... : $%02lx", (U32) si.cmd[3] );
	USBERROR( "MSD : cmd[4] ........... : $%02lx", (U32) si.cmd[4] );
	USBERROR( "MSD : cmd[5] ........... : $%02lx", (U32) si.cmd[5] );

	if ( ( msddisk->msddisk_Removable ) && ( MSD_SCSI_MediaCommand( ioreq ) ) &&
		( si.cmd[0] != 0x1b ) && ( si.cmd[0] != 0x1e ) )
	{
		U32 generation;
		S32 ready;

		generation = msddisk->msddisk_DiskChangeCount;

		ready = MSD_Disk_MediaCheck( usbbase, msddisk );

		if ( ( ! ready ) || ( generation != msddisk->msddisk_DiskChangeCount ) )
		{
			ioreq->io_Error = TDERR_DiskChanged;
			goto bailout;
		}
	}

	if ( ( msddev->msddev_SubClass == MSD_SubClass_UFI ) && ( si.cmd[0] == 0x04 ) )
	{
		ioreq->io_Error = MSD_UFI_CheckFormat( usbbase, msddisk, scsi );

		if ( ioreq->io_Error )
		{
			goto bailout;
		}
	}

	if ( ( si.cmd[0] == 0x42 ) && ( msddisk->msddisk_DeviceType == DG_DIRECT_ACCESS ) )
	{
		ioreq->io_Error = MSD_SCSI_CheckUnmap( usbbase, msddisk, scsi );

		if ( ioreq->io_Error )
		{
			goto bailout;
		}
	}

	if ( ( si.cmd[0] == 0x1b ) && ( ( si.cmd[4] & 3 ) == 2 ) )
	{
		U32 generation;
		S32 ready;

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

	__HDSCSI_Default( usbbase, ioreq, & si );

	if ( ( msddev->msddev_SubClass == MSD_SubClass_UFI ) && ( si.cmd[0] == 0x04 ) )
	{
		U64 blocks;
		U32 size;

		if ( ! ioreq->io_Error )
		{
			if ( MSD_SCSI_GetCapacity( usbbase, msddisk, &blocks, &size ) )
			{
				if ( ( blocks != msddisk->msddisk_TotalBlocks ) || ( size != msddisk->msddisk_Block_Size ) )
				{
					MSD_Disk_MediaLost( usbbase, msddisk );

					MSD_Disk_MediaCheck( usbbase, msddisk );
				}
			}
			else if ( msddisk->msddisk_Block_Size )
			{
				MSD_Disk_MediaLost( usbbase, msddisk );
			}
		}
		else if ( ( ioreq->io_Error == HFERR_Phase ) || ( ioreq->io_Error == IOERR_ABORTED ) )
		{
			MSD_Disk_MediaLost( usbbase, msddisk );
		}
	}

	else if ( ( ! ioreq->io_Error ) || ( ioreq->io_Error == HFERR_Phase ) )
	{
		if ( ( si.cmd[0] == 0x04 ) || ( si.cmd[0] == 0x15 ) || ( si.cmd[0] == 0x55 ) ||
			( ( si.cmd[0] == 0x1b ) && ( si.cmd[4] & 2 ) ) )
		{
			MSD_Disk_MediaLost( usbbase, msddisk );
		}
	}

#ifdef MSD_DEBUG
	if ( ( msddisk->msddisk_DeviceType == DG_CDROM ) &&
		( ( si.cmd[0] == SCSI_DA_READ_CAPACITY ) || ( si.cmd[0] == 0x43 ) ) )
	{
		MSDDEBUG( "MSD: LUN %lu optical SCSI $%02lX, status $%02lX, error %ld, %lu/%lu bytes\n",
			msddisk->msddisk_Lun, (U32) si.cmd[0], (U32) scsi->scsi_Status,
			(S32) ioreq->io_Error, scsi->scsi_Actual, scsi->scsi_Length );
	}
#endif

bailout:

	TASK_NAME_LEAVE();
	return( reply );
}

#endif
// --
