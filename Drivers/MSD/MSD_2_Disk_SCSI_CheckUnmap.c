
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

SEC_CODE S32
MSD_SCSI_CheckUnmap( struct USBBase *usbbase, struct MSDDisk *msddisk, const struct SCSICmd *scsi )
{
	const U8 *data;
	const U8 *cdb;

	U64 first;
	U32 blocks;
	U32 total;
	U32 descriptors;
	U32 length;
	U32 offset;
	U32 index;
	U32 generation;
	U32 alignment;
	U32 granularity;
	U32 remainder;
	U32 bit;
	U32 protected;

	data = (PTR) scsi->scsi_Data;
	cdb = scsi->scsi_Command;
	length = scsi->scsi_Length;
	generation = msddisk->msddisk_DiskChangeCount;

	if ( ( ! msddisk->msddisk_MaxUnmapBlocks ) || ( ! msddisk->msddisk_MaxUnmapDescriptors ) )
	{
		return ( IOERR_NOCMD );
	}

	if ( ( scsi->scsi_CmdLength != 10 ) || ( scsi->scsi_Flags & SCSIF_READ ) ||
		( length < 24 ) || ( length != ( (U32) cdb[7] << 8 | cdb[8] ) ) ||
		( cdb[1] ) || ( cdb[2] ) || ( cdb[3] ) || ( cdb[4] ) || ( cdb[5] ) || ( cdb[6] & 0xe0 ) )
	{
		return ( IOERR_BADLENGTH );
	}

	descriptors = ( (U32) data[2] << 8 ) | data[3];

	if ( ( ( (U32) data[0] << 8 | data[1] ) != length - 2 ) || ( descriptors != length - 8 ) ||
		( descriptors & 15 ) || ( descriptors / 16 > msddisk->msddisk_MaxUnmapDescriptors ) ||
		( data[4] ) || ( data[5] ) || ( data[6] ) || ( data[7] ) )
	{
		return ( IOERR_BADLENGTH );
	}

	total = 0;
	granularity = msddisk->msddisk_UnmapGranularity;
	alignment = msddisk->msddisk_UnmapAlignment & 0x7fffffff;

	for ( offset = 8; offset < length; offset += 16 )
	{
		first = 0;

		for ( index = 0; index < 8; index++ )
		{
			first = ( first << 8 ) | data[offset + index];
		}

		blocks = ( (U32) data[offset + 8] << 24 ) | ( (U32) data[offset + 9] << 16 ) |
			( (U32) data[offset + 10] << 8 ) | data[offset + 11];

		if ( ( ! blocks ) || ( first >= msddisk->msddisk_TotalBlocks ) ||
			( blocks > msddisk->msddisk_TotalBlocks - first ) ||
			( blocks > msddisk->msddisk_MaxUnmapBlocks - total ) ||
			( data[offset + 12] ) || ( data[offset + 13] ) || ( data[offset + 14] ) || ( data[offset + 15] ) )
		{
			return ( IOERR_BADADDRESS );
		}

		// Use a bitwise remainder to avoid a 64-bit division runtime dependency.
		remainder = 0;

		if ( granularity )
		{
			for ( bit = 64; bit; bit-- )
			{
				U32 carry;

				carry = remainder >> 31;
				remainder = ( remainder << 1 ) | ( ( first >> ( bit - 1 ) ) & 1 );

				if ( ( carry ) || ( remainder >= granularity ) )
				{
					remainder -= granularity;
				}
			}
		}

		// Respect the advertised optimal alignment when the device supplies one.
		if ( ( granularity ) && ( msddisk->msddisk_UnmapAlignment & 0x80000000 ) &&
			( ( alignment >= granularity ) || ( first < alignment ) ||
			  ( remainder != alignment ) || ( blocks % granularity ) ) )
		{
			return ( IOERR_BADADDRESS );
		}

		total += blocks;
	}

	if ( ( MSD_SCSI_GetWriteProtect( usbbase, msddisk, &protected ) ) && ( protected ) )
	{
		return ( TDERR_WriteProt );
	}

	return ( ( msddisk->msddisk_MediaPresent && generation == msddisk->msddisk_DiskChangeCount ) ?
		0 : TDERR_DiskChanged );
}

// --
