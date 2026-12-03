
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
MSD_UFI_SendADSC( struct USBBase *usbbase, struct MSDDisk *msddisk, U8 *cdb )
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
	setup->Length = LE_SWAP16( MSD_UFI_CDB_SIZE );
	ioreq->io_Command = CMD_WRITE;
	ioreq->io_Data = cdb;
	ioreq->io_Length = MSD_UFI_CDB_SIZE;
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( *setup );
	ioreq->io_AllowShortPackets = FALSE;
	ioreq->io_TimeOut = MSD_UFI_TIMEOUT;

	MSD_TransferIO( usbbase, msddev, ioreq );

	ioreq->io_Data = NULL;
	error = ioreq->io_Error;

	if ( error == USB2Err_Device_Detached )
	{
		MSD_Disk_Detach( usbbase, msddisk );
	}

	if ( ( ! error ) && ( ioreq->io_Actual != MSD_UFI_CDB_SIZE ) )
	{
		return ( USB2Err_Host_RuntPacket );
	}

	return ( error );
}

// --

SEC_CODE S32
MSD_UFI_SupportedCommand( const struct MSDDisk *msddisk, const struct DoBulkStruct *dbs )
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
		case 0x01: // REZERO UNIT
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

		case 0x04: // FORMAT UNIT
		case 0x55: // MODE SELECT(10)
			length = 10;
			direction = DOBULKF_DIR_OUT;
			bytes = ( (U32) cdb[7] << 8 ) | cdb[8];
			break;

		case 0x2b: // SEEK(10)
		case 0x2f: // VERIFY(10)
			if ( ( cdb[0] == 0x2f ) && ( cdb[1] & 2 ) )
			{
				return ( FALSE );
			}

			length = 10;
			direction = DOBULKF_DIR_OUT;
			bytes = 0;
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
		case 0x2e: // WRITE AND VERIFY
			length = 10;
			direction = cdb[0] == 0x28 ? DOBULKF_DIR_IN : DOBULKF_DIR_OUT;
			bytes = ( (U32) cdb[7] << 8 ) | cdb[8];
			blocks = TRUE;
			break;

		case 0xa8: // READ(12)
		case 0xaa: // WRITE(12)
			length = MSD_UFI_CDB_SIZE;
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

	if ( ( ( dbs->dbs_Command_Length != length ) && ( dbs->dbs_Command_Length != MSD_UFI_CDB_SIZE ) ) ||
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
