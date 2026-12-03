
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

SEC_CODE static U32
ReadFormatCapacities( struct USBBase *usbbase, struct MSDDisk *msddisk, U8 *data, U32 length )
{
	struct DoBulkResult result;
	struct DoBulkStruct dbs;

	MEM_SET( &dbs, 0, sizeof( dbs ) );

	dbs.dbs_Result = &result;
	dbs.dbs_Flags = DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
	dbs.dbs_Command_Length = 10;
	dbs.dbs_Data = data;
	dbs.dbs_Data_Length = length;
	dbs.cmd[0] = 0x23;
	dbs.cmd[8] = length;

	if ( ! MSD_Disk_DoBulk( usbbase, msddisk, &dbs ) )
	{
		MSD_Disk_CommandError( usbbase, msddisk, &result );

		return ( 0 );
	}

	return ( result.csw_DataActual );
}

// --

SEC_CODE U32
MSD_SCSI_UnformattedMedia( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	U8 data[12];
	U32 actual;

	actual = ReadFormatCapacities( usbbase, msddisk, data, sizeof( data ) );

	return ( ( actual >= 12 ) && ( data[3] >= 8 ) && ( ( data[8] & 3 ) == 1 ) );
}

// --

SEC_CODE S32
MSD_UFI_CheckFormat( struct USBBase *usbbase, struct MSDDisk *msddisk, const struct SCSICmd *scsi )
{
	const U8 *cdb;
	const U8 *data;

	U8 capacities[252];
	U32 blocks;
	U32 size;
	U32 tracks;
	U32 actual;
	U32 offset;
	U32 end;
	U32 type;
	U32 generation;
	U32 protected;

	cdb = scsi->scsi_Command;
	data = (PTR) scsi->scsi_Data;
	generation = msddisk->msddisk_DiskChangeCount;

	if ( ( ( scsi->scsi_CmdLength != 10 ) && ( scsi->scsi_CmdLength != 12 ) ) ||
		( scsi->scsi_Length != 12 ) || ( scsi->scsi_Flags & SCSIF_READ ) ||
		( cdb[1] != 0x17 ) || ( cdb[3] ) || ( cdb[4] > 1 ) || ( cdb[5] ) || ( cdb[6] ) ||
		( cdb[7] ) || ( cdb[8] != 12 ) || ( cdb[9] ) ||
		( ( scsi->scsi_CmdLength == 12 ) && ( ( cdb[10] ) || ( cdb[11] ) ) ) ||
		( data[0] ) || ( ( data[1] & 0xfe ) != 0xb0 ) || ( data[2] ) || ( data[3] != 8 ) || ( data[8] ) )
	{
		return ( IOERR_BADLENGTH );
	}

	blocks = ( (U32) data[4] << 24 ) | ( (U32) data[5] << 16 ) | ( (U32) data[6] << 8 ) | data[7];
	size = ( (U32) data[9] << 16 ) | ( (U32) data[10] << 8 ) | data[11];
	tracks = 0;

	if ( ( size == 512 ) && ( ( blocks == 1440 ) || ( blocks == 2880 ) ) )
	{
		tracks = 80;
	}
	else if ( ( size == 1024 ) && ( blocks == 1232 ) )
	{
		tracks = 77;
	}

	if ( cdb[2] >= tracks )
	{
		return ( IOERR_BADADDRESS );
	}

	actual = ReadFormatCapacities( usbbase, msddisk, capacities, sizeof( capacities ) );

	if ( ( ! msddisk->msddisk_MediaPresent ) || ( generation != msddisk->msddisk_DiskChangeCount ) )
	{
		return ( TDERR_DiskChanged );
	}

	if ( ( actual < 12 ) || ( capacities[3] < 8 ) || ( capacities[3] & 7 ) ||
		( capacities[3] > actual - 4 ) )
	{
		return ( TDERR_NotSpecified );
	}

	type = capacities[8] & 3;

	if ( ( type != 1 ) && ( type != 2 ) )
	{
		return ( TDERR_DiskChanged );
	}

	// Unformatted media may report only the maximum descriptor.
	offset = ( type == 1 && capacities[3] == 8 ) ? 4 : 12;
	end = 4 + capacities[3];

	for ( ; offset < end; offset += 8 )
	{
		if ( ( capacities[offset] == data[4] ) && ( capacities[offset + 1] == data[5] ) &&
			( capacities[offset + 2] == data[6] ) && ( capacities[offset + 3] == data[7] ) &&
			( capacities[offset + 5] == data[9] ) && ( capacities[offset + 6] == data[10] ) &&
			( capacities[offset + 7] == data[11] ) )
		{
			if ( ( MSD_SCSI_GetWriteProtect( usbbase, msddisk, &protected ) ) && ( protected ) )
			{
				return ( TDERR_WriteProt );
			}

			return ( ( msddisk->msddisk_MediaPresent && generation == msddisk->msddisk_DiskChangeCount ) ?
				0 : TDERR_DiskChanged );
		}
	}

	return ( IOERR_BADADDRESS );
}

// --
