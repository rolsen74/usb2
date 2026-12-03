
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
ReadPage( struct USBBase *usbbase, struct MSDDisk *msddisk, U8 page, U8 *data, U32 length )
{
	struct DoBulkResult result;
	struct DoBulkStruct command;

	U32 bytes;

	MEM_SET( &command, 0, sizeof( command ) );

	command.dbs_Result = &result;
	command.dbs_Flags = DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
	command.dbs_Command_Length = 6;
	command.dbs_Data = data;
	command.dbs_Data_Length = length;
	command.cmd[0] = 0x12;
	command.cmd[1] = 1;
	command.cmd[2] = page;
	command.cmd[4] = length;

	if ( ! MSD_Disk_DoBulk( usbbase, msddisk, &command ) )
	{
		MSD_Disk_CommandError( usbbase, msddisk, &result );

		return ( 0 );
	}

	if ( ( result.csw_DataActual < 4 ) || ( data[0] ) || ( data[1] != page ) )
	{
		return ( 0 );
	}

	bytes = ( (U32) data[2] << 8 ) | data[3];

	return ( MIN( bytes, result.csw_DataActual - 4 ) );
}

// --

SEC_CODE static U32
Read32( const U8 *data )
{
	return ( ( (U32) data[0] << 24 ) | ( (U32) data[1] << 16 ) | ( (U32) data[2] << 8 ) | data[3] );
}

// --

SEC_CODE void
MSD_SCSI_GetBlockLimits( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	U8 data[255];
	U32 actual;
	U32 index;
	S32 limits;
	S32 provisioning;

	if ( ( msddisk->msddisk_DeviceType != DG_DIRECT_ACCESS ) ||
		( msddisk->msddisk_MSDDev->msddev_SubClass != MSD_SubClass_SCSI ) )
	{
		return;
	}

	limits = FALSE;
	provisioning = FALSE;

	actual = ReadPage( usbbase, msddisk, 0, data, sizeof( data ) );

	for ( index = 0; index < actual; index++ )
	{
		limits |= data[4 + index] == 0xb0;
		provisioning |= data[4 + index] == 0xb2;
	}

	if ( ! limits )
	{
		return;
	}

	actual = ReadPage( usbbase, msddisk, 0xb0, data, sizeof( data ) );

	if ( actual >= 8 )
	{
		msddisk->msddisk_MaxTransferBlocks = Read32( data + 8 );
	}

	if ( ( actual < 32 ) || ( ! provisioning ) )
	{
		return;
	}

	msddisk->msddisk_MaxUnmapBlocks = Read32( data + 20 );
	msddisk->msddisk_MaxUnmapDescriptors = Read32( data + 24 );
	msddisk->msddisk_UnmapGranularity = Read32( data + 28 );
	msddisk->msddisk_UnmapAlignment = Read32( data + 32 );

	actual = ReadPage( usbbase, msddisk, 0xb2, data, sizeof( data ) );

	if ( ( actual < 4 ) || ( ! ( data[5] & 0x80 ) ) )
	{
		msddisk->msddisk_MaxUnmapBlocks = 0;
		msddisk->msddisk_MaxUnmapDescriptors = 0;
	}
}

// --
