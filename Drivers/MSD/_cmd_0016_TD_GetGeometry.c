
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
// The UFI reply is 8 header bytes and one 32-byte page. Allow an
// additional 8 bytes for devices returning a SCSI block descriptor.
SEC_CODE static S32
UFI_GetGeometry( struct USBBase *usbbase, struct MSDDisk *msddisk, struct DriveGeometry *geometry, U64 blocks )
{
	struct DoBulkResult result;
	struct DoBulkStruct command;

	U8 data[48];
	U32 actual;
	U32 offset;
	U32 heads;
	U32 sectors;
	U32 cylinders;
	U32 sectorSize;

	MEM_SET( &command, 0, sizeof( command ) );

	MEM_SET( data, 0, sizeof( data ) );

	command.dbs_Flags = DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
	command.dbs_Result = &result;
	command.dbs_Command_Length = 10;
	command.dbs_Data = data;
	command.dbs_Data_Length = sizeof( data );
	command.cmd[0] = 0x5a;
	command.cmd[2] = 0x05;
	command.cmd[8] = sizeof( data );

	if ( ! MSD_Disk_DoBulk( usbbase, msddisk, &command ) )
	{
		return ( MSD_Disk_CommandError( usbbase, msddisk, &result ) );
	}

	if ( result.MediaChanged )
	{
		return ( TDERR_DiskChanged );
	}

	actual = ( (U32) data[0] << 8 ) + data[1] + 2;
	offset = 8;

	if ( ( result.csw_DataActual > sizeof( data ) ) || ( actual > result.csw_DataActual ) || ( actual < 40 ) )
	{
		return ( TDERR_NotSpecified );
	}

	// UFI reserves header bytes 6 and 7. Prefer the standard page offset.
	if ( ( ( data[8] & 0x3f ) != 0x05 ) && ( actual == sizeof( data ) ) &&
		( ! data[6] ) && ( data[7] == 8 ) )
	{
		offset += 8;
	}

	if ( ( ( data[offset] & 0x3f ) != 0x05 ) || ( data[offset + 1] != 30 ) )
	{
		return ( TDERR_NotSpecified );
	}

	heads = data[offset + 4];
	sectors = data[offset + 5];
	sectorSize = ( (U32) data[offset + 6] << 8 ) | data[offset + 7];
	cylinders = ( (U32) data[offset + 8] << 8 ) | data[offset + 9];

	if ( ( ! heads ) || ( ! sectors ) || ( ! cylinders ) ||
		( sectorSize != geometry->dg_SectorSize ) || ( (U64) heads * sectors * cylinders != blocks ) )
	{
		return ( TDERR_NotSpecified );
	}

	geometry->dg_Heads = heads;
	geometry->dg_TrackSectors = sectors;
	geometry->dg_CylSectors = heads * sectors;
	geometry->dg_Cylinders = cylinders;

	return ( 0 );
}

// --

SEC_CODE S32 MSD_Cmd_0016_TD_GetGeometry( struct USBBase *usbbase, struct MSDDevice *msddev, struct IOStdReq *ioreq )
{
struct DriveGeometry tmp_dg;
struct MSDDisk *msddisk;
U32 blk_size;	// Block size 512/2048
U32 tmp_size;
U64 blk_secs;	// Total Sectors
U32 actual;
U32 change_count;
S32 geometry_error;
S32 capacity_ok;
S32 reply;

	TASK_NAME_ENTER( "MSD : TD_GetGeometry" );
	USBERROR( "MSD : _cmd_0016_TD_GetGeometry" );

	reply = TRUE;
	msddisk = (PTR) ioreq->io_Unit;
	ioreq->io_Actual = 0;

	if ( ( msddisk->msddisk_Removable ) || ( ! msddisk->msddisk_MediaPresent ) )
	{
		MSD_Disk_MediaCheck( usbbase, msddisk );
	}

	if ( ( msddev->msddev_Detached ) ||
		( msddev->msddev_Register->reg_Function->fkt_Detach ) ||
		( ! msddisk->msddisk_MediaPresent ) || ( ! msddisk->msddisk_Block_Size ) )
	{
		ioreq->io_Error = TDERR_DiskChanged;

		goto bailout;
	}


	if (( ! ioreq->io_Data ) || ( ! ioreq->io_Length ))
	{
		ioreq->io_Error = IOERR_BADLENGTH;
		USBERROR( "MSD : NULL Pointer" );
		goto bailout;
	}

	actual = MIN( ioreq->io_Length, sizeof( struct DriveGeometry ));

	#if 0
	// If unchanged, return cached geometry
	if ( msddisk->msddisk_GeoChangeCount == msddisk->msddisk_DiskChangeCount )
	{
		USBERROR( "MSD : No change" );
		MEM_COPY( & msddisk->msddisk_Geometry, ioreq->io_Data, actual );
		ioreq->io_Actual = actual;
		ioreq->io_Error = 0;
		goto bailout;
	}
	#endif

	MEM_SET( & tmp_dg, 0, sizeof( struct DriveGeometry ));

	change_count = msddisk->msddisk_DiskChangeCount;

	capacity_ok = MSD_SCSI_GetCapacity( usbbase, msddisk, &blk_secs, &blk_size );

	if ( ( msddev->msddev_Detached ) ||
		( msddev->msddev_Register->reg_Function->fkt_Detach ) || ( ! msddisk->msddisk_MediaPresent ) ||
		( change_count != msddisk->msddisk_DiskChangeCount ) )
	{
		ioreq->io_Error = TDERR_DiskChanged;

		goto bailout;
	}

	if ( ! capacity_ok )
	{
		USBERROR( "MSD : MSD_SCSI_GetCapacity() failed" );
		ioreq->io_Error = TDERR_NotSpecified;
		goto bailout;
	}

	// Fallback for devices without reliable physical geometry.
	tmp_dg.dg_SectorSize	= (U32) blk_size;
	tmp_dg.dg_TotalSectors	= ( blk_secs > 0xffffffffULL ) ? 0xffffffffUL : (U32) blk_secs;
	tmp_dg.dg_Cylinders		= tmp_dg.dg_TotalSectors;
	tmp_dg.dg_CylSectors	= 1;
	tmp_dg.dg_Heads			= 1;
	tmp_dg.dg_TrackSectors	= 1;
	tmp_dg.dg_BufMemType	= MEMF_PUBLIC;
	tmp_dg.dg_DeviceType	= msddisk->msddisk_DeviceType;
	tmp_dg.dg_Flags			= ( msddisk->msddisk_Removable ) ? DGF_REMOVABLE : 0 ;
	tmp_dg.dg_Reserved		= 0;

	if ( msddev->msddev_SubClass == MSD_SubClass_UFI )
	{
		geometry_error = UFI_GetGeometry( usbbase, msddisk, &tmp_dg, blk_secs );

		if ( ( geometry_error == TDERR_DiskChanged ) || ( msddev->msddev_Detached ) ||
			( msddev->msddev_Register->reg_Function->fkt_Detach ) || ( ! msddisk->msddisk_MediaPresent ) ||
			( change_count != msddisk->msddisk_DiskChangeCount ) )
		{
			ioreq->io_Error = TDERR_DiskChanged;

			goto bailout;
		}
	}

	// Update Internal Buffers
	MEM_COPY( & tmp_dg, & msddisk->msddisk_Geometry, sizeof( struct DriveGeometry ));
	msddisk->msddisk_GeoChangeCount = msddisk->msddisk_DiskChangeCount;
//	msddisk->msddisk_Block_Size = (U32) blk_size;
	msddisk->msddisk_TotalBlocks = blk_secs;

	// Mask and Shift is too avoid 64bit compiler __umoddi3 and __udivi3 functions
	msddisk->msddisk_Block_Size = blk_size;
	msddisk->msddisk_Block_Mask = blk_size - 1;
	msddisk->msddisk_Block_Shift = 0;

	tmp_size = blk_size;
	while( tmp_size > 1 )
	{
		msddisk->msddisk_Block_Shift++;
		tmp_size >>= 1;
	}

	// --
	// Update User Buffers
	MEM_COPY( & msddisk->msddisk_Geometry, ioreq->io_Data, actual );
	ioreq->io_Actual = actual;
	ioreq->io_Error = 0;

	MSDDEBUG( "MSD: unit %lu geometry, %lu sectors of %lu bytes\n",
		msddisk->msddisk_UnitNr, tmp_dg.dg_TotalSectors, tmp_dg.dg_SectorSize );

bailout:

	TASK_NAME_LEAVE();
	return( reply );
}

// --
