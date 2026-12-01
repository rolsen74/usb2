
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

static S32
Unsupported( const struct MSDUASResult *result )
{
	const U8 *sense;
	U32 offset;
	U32 remaining;
	U32 descriptor;
	U8 format;

	sense = result->Sense;

	if ( ( result->Status != 0x02 ) || ( result->SenseLength < 8 ) ||
		( sense[7] > result->SenseLength - 8 ) )
	{
		return ( FALSE );
	}

	format = sense[0] & 0x7f;

	if ( format == 0x70 )
	{
		return ( ( sense[7] >= 6 ) && ( ( sense[2] & 0x0f ) == 5 ) && ( sense[12] == 0x20 ) && ( ! sense[13] ) );
	}

	if ( ( format != 0x72 ) || ( ( sense[1] & 0x0f ) != 5 ) || ( sense[2] != 0x20 ) || ( sense[3] ) )
	{
		return ( FALSE );
	}

	offset = 8;
	remaining = sense[7];

	while ( remaining )
	{
		if ( remaining < 2 )
		{
			return ( FALSE );
		}

		descriptor = 2 + sense[offset + 1];

		if ( descriptor > remaining )
		{
			return ( FALSE );
		}

		offset += descriptor;
		remaining -= descriptor;
	}

	return ( TRUE );
}

// --

SEC_CODE S32
MSD_UAS_ReportLuns( struct USBBase *usbbase, struct MSDDevice *msddev, U8 *present )
{
	struct DoBulkStruct command;
	struct MSDUASResult result;

	U8 data[8 + 8 * MSD_UAS_LUNS];
	const U8 *address;
	U32 length;
	U32 offset;
	U32 count;
	U32 byte;
	U8 lun;
	U8 bit;

	MEM_SET( present, 0, MSD_UAS_LUNS / 8 );

	MEM_SET( &command, 0, sizeof( command ) );

	command.dbs_Flags = DOBULKF_DIR_IN | DOBULKF_SHORT_OK;
	command.dbs_Command_Length = 12;
	command.dbs_Data = data;
	command.dbs_Data_Length = sizeof( data );
	command.cmd[0] = 0xa0;
	command.cmd[8] = sizeof( data ) >> 8;
	command.cmd[9] = sizeof( data ) & 0xff;

	if ( ! MSD_UAS_Exchange( usbbase, msddev, 0, &command, &result ) )
	{
		if ( result.USBError == USB2Err_Device_Detached )
		{
			// Discovery runs before any disk has been published.
			msddev->msddev_Detached = TRUE;
		}

		return ( FALSE );
	}

	if ( result.Status )
	{
		if ( ( ! command.dbs_Data_Actual ) && ( Unsupported( &result ) ) )
		{
			present[0] = 1;

			return ( TRUE );
		}

		return ( FALSE );
	}

	if ( command.dbs_Data_Actual < 8 )
	{
		return ( FALSE );
	}

	length = ( (U32) data[0] << 24 ) | ( (U32) data[1] << 16 ) | ( (U32) data[2] << 8 ) | data[3];

	if ( ( length % 8 ) || ( length != command.dbs_Data_Actual - 8 ) )
	{
		return ( FALSE );
	}

	count = 0;

	for ( offset = 8; offset < command.dbs_Data_Actual; offset += 8 )
	{
		address = data + offset;

		if ( ( address[0] & 0xc0 ) == 0xc0 )
		{
			// The method and length share the first byte of an extended address.
			switch ( address[0] )
			{
				case 0xc1: byte = 2; break; // Well-known LUN
				case 0xd2: byte = 4; break; // Extended flat space
				case 0xe2: byte = 6; break; // Long extended flat space
				case 0xfd: // T11
				case 0xfe: // FC-SB-5
				case 0xff: byte = 8; break; // LUN not specified
				default: return ( FALSE );
			}

			for ( ; byte < 8; byte++ )
			{
				if ( address[byte] )
				{
					return ( FALSE );
				}
			}
		}

		// The Command IU supports a one-byte peripheral LUN on bus zero.
		if ( address[0] | address[2] | address[3] | address[4] | address[5] | address[6] | address[7] )
		{
			continue;
		}

		lun = address[1];
		bit = 1U << ( lun % 8 );

		if ( present[lun / 8] & bit )
		{
			return ( FALSE );
		}

		present[lun / 8] |= bit;
		count++;
	}

	return ( count != 0 );
}

#endif

// --
