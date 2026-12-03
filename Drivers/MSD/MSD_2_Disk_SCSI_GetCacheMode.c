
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
ReadCacheMode( struct USBBase *usbbase, struct MSDDisk *msddisk, S32 wide )
{
	struct DoBulkResult result;
	struct DoBulkStruct command;

	U8 data[32];
	U32 header;
	U32 available;
	U32 offset;

	MEM_SET( &command, 0, sizeof( command ) );

	header = wide ? 8 : 4;
	command.dbs_Result = &result;
	command.dbs_Flags = DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
	command.dbs_Command_Length = wide ? 10 : 6;
	command.dbs_Data = data;
	command.dbs_Data_Length = sizeof( data );
	command.cmd[0] = wide ? 0x5a : 0x1a;
	command.cmd[1] = 0x08;
	command.cmd[2] = 0x08;
	command.cmd[wide ? 8 : 4] = sizeof( data );

	if ( ! MSD_Disk_DoBulk( usbbase, msddisk, &command ) )
	{
		MSD_Disk_CommandError( usbbase, msddisk, &result );

		return ( FALSE );
	}

	if ( result.csw_DataActual < header )
	{
		return ( FALSE );
	}

	if ( wide )
	{
		available = ( (U32) data[0] << 8 | data[1] ) + 2;
		offset = header + ( (U32) data[6] << 8 | data[7] );
	}
	else
	{
		available = (U32) data[0] + 1;
		offset = header + data[3];
	}

	available = MIN( result.csw_DataActual, available );

	if ( ( available < offset + 3 ) || ( ( data[offset] & 0x7f ) != 0x08 ) ||
		( ! data[offset + 1] ) || ( data[offset + 1] > available - offset - 2 ) )
	{
		return ( FALSE );
	}

	msddisk->msddisk_CacheDisabled = ! ( data[offset + 2] & 0x04 );

	return ( TRUE );
}

// --

SEC_CODE void
MSD_SCSI_GetCacheMode( struct USBBase *usbbase, struct MSDDisk *msddisk )
{
	msddisk->msddisk_CacheDisabled = FALSE;

	if ( msddisk->msddisk_DeviceType != DG_DIRECT_ACCESS )
	{
		return;
	}

	if ( ( msddisk->msddisk_MSDDev->msddev_SubClass == MSD_SubClass_SCSI ) &&
		( ReadCacheMode( usbbase, msddisk, FALSE ) ) )
	{
		return;
	}

	if ( msddisk->msddisk_MediaPresent )
	{
		ReadCacheMode( usbbase, msddisk, TRUE );
	}
}

// --
