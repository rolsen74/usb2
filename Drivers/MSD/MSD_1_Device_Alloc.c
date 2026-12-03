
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

SEC_CODE static struct USB2_Interface_Desc *
FindBOT( struct USB2_DriverMessage *msg, U32 remaining )
{
	struct USB2_Interface_Desc *descriptor;

	U8 *data;
	U32 length;
	U32 directions;

	data = (PTR) msg->ConfigDescriptors;
	descriptor = NULL;
	directions = 0;

	if ( ! data )
	{
		return ( NULL );
	}

	while ( remaining >= 2 )
	{
		length = data[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			return ( NULL );
		}

		if ( data[1] == DSCTYPE_Interface )
		{
			if ( directions == 3 )
			{
				return ( descriptor );
			}

			descriptor = NULL;
			directions = 0;

			if ( ( length >= sizeof( *descriptor ) ) &&
				( data[2] == msg->InterfaceDescriptor->InterfaceNumber ) &&
				( data[5] == USBCLASS_Mass_Storage ) &&
				( data[6] == msg->InterfaceDescriptor->InterfaceSubClass ) &&
				( data[7] == MSD_Protocol_Bulk ) )
			{
				descriptor = (PTR) data;
			}
		}
		else if ( ( descriptor ) && ( data[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) &&
			( ( data[3] & EPATT_Type_Mask ) == EPATT_Type_Bulk ) &&
			( EPADR_Dir_Number( data[2] ) ) && ( ! ( data[2] & 0x70 ) ) )
		{
			directions |= ( data[2] & EPADR_Dir_In ) ? 1 : 2;
		}

		data += length;
		remaining -= length;
	}

	return ( ( ( ! remaining ) && ( directions == 3 ) ) ? descriptor : NULL );
}

// --

SEC_CODE struct MSDDevice *MSD_Device_Alloc( struct USBBase *usbbase, struct USB2_DriverMessage *msg )
{
struct USB2_Interface_Desc *ifcdsc;
struct USB2_Interface_Desc *bot;
struct RealRegister *reg;
struct MSDDevice *msddev;
struct MSDDisk *msddisk;
struct MSDDisk *next;
struct USB2UnitIdentity identity;
struct USB2_DevicePolicy policy;
U32 do_bulk_out;
U32 do_bulk_in;
S32 do_cbi;
U32 MaxLun;
U32 ifcnr;
S32 error;
U32 lun;
U32 quirks;
S32 try_bot_alt;
#ifdef MSD_UAS
S32 avoid_uas;
U8 present[MSD_UAS_LUNS / 8];
#endif

	TASK_NAME_ENTER( "MSD_Device_Alloc" );
	USBERROR( "MSD : MSD_Device_Alloc" );

	// ---

	error = TRUE;

	msddev = MEM_ALLOCVEC( sizeof( struct MSDDevice ), TRUE );

	if ( ! msddev )
	{
		USBERROR( "MSD : MSD_Device_Alloc : Error allocating memory" );
		goto bailout;
	}

	msddev->msddev_StartMsg = msg;
	msddev->msddev_MSDBase = usbbase->usb_MSDDevice;
	msddev->msddev_References = 1;

	// ---
	// BeginIO MsgPort

	if ( ! MSGPORT_INIT( & msddev->msddev_MsgPort_Begin ))
	{
		USBDEBUG( "MSD : MSD_Device_Alloc : Begin MsgPort init failed" );
		goto bailout;
	}

	// ---

	reg = REGISTER_REGISTERTAGS(
		USB2Tag_Reg_DriverMessage, msg,
		USB2Tag_Reg_Title, "MSD",
		TAG_END
	);

	if ( ! reg )
	{
		USBERROR( "MSD : MSD_Device_Alloc : Error Registering Device" );
		goto bailout;
	}

	msddev->msddev_Register = reg;
	msddev->msddev_Res_Control = reg->reg_Public.Res_Control;

	ifcdsc	= msg->InterfaceDescriptor;
	ifcnr	= ifcdsc->InterfaceNumber;

	USB2_ReadUnitIdentity( &identity, msg, 0 );

	USB2_GetDevicePolicy( usbbase, &identity, &policy, &msddev->msddev_Defaults );

	msddev->msddev_Quirks = MSD_GetQuirks( usbbase, msg->VendorID, msg->DeviceID,
		LE_SWAP16( reg->reg_Function->fkt_DeviceDescriptor->DeviceVers ) );

	msddev->msddev_MountPolicy = policy.Mount;
	bot = FindBOT( msg, reg->reg_Function->fkt_Config_Desc_Size );
	quirks = msddev->msddev_Quirks;
	try_bot_alt = ifcdsc->InterfaceProtocol != MSD_Protocol_Bulk;
#ifdef MSD_UAS
	avoid_uas = ( msddev->msddev_Quirks & MSD_QUIRK_PREFER_BOT ) &&
		( ! ( policy.Compatibility & USB2_COMPAT_AUTO_STORAGE ) );
#endif

	if ( msddev->msddev_Quirks )
	{
		MSDDEBUG( "MSD: %04lX:%04lX firmware %04lX quirks $%lx\n",
			(U32) msg->VendorID, (U32) msg->DeviceID, (U32) LE_SWAP16( reg->reg_Function->fkt_DeviceDescriptor->DeviceVers ),
			(U32) msddev->msddev_Quirks );
	}

	msddev->msddev_InterfaceNr = ifcnr;
	msddev->msddev_SubClass = ifcdsc->InterfaceSubClass;

#ifdef MSD_UAS
	if ( ( ! avoid_uas ) && ( ! ( policy.Compatibility & USB2_COMPAT_PREFER_BOT ) ) &&
		( msddev->msddev_SubClass == MSD_SubClass_SCSI ) )
	{
		error = MSD_UAS_Open( usbbase, msddev, msg );

		if ( error )
		{
			try_bot_alt = TRUE;

			if ( error > 0 )
			{
				msddev->msddev_Quirks = 0;
				msddev->msddev_Protocol = MSD_Protocol_UAS;

				if ( MSD_UAS_ReportLuns( usbbase, msddev, present ) )
				{
					error = TRUE;
					MaxLun = MSD_UAS_LUNS - 1;
					goto allocate_disks;
				}
			}

			goto fallback_bot;
		}
	}

	goto select_transport;

fallback_bot:
	while ( ( msddisk = NODE_REMHEAD( &msddev->msddev_MSDDisk_Header ) ) )
	{
		MSD_Disk_Free( usbbase, msddisk );
	}

	MSD_UAS_Close( usbbase, msddev );

	if ( ! bot )
	{
		error = TRUE;
		goto bailout;
	}

select_transport:
#endif
	error = TRUE;

	if ( ( bot ) && ( try_bot_alt ) &&
		( ( ifcdsc->InterfaceProtocol == MSD_Protocol_UAS ) || ( msddev->msddev_SubClass == MSD_SubClass_SCSI ) ) )
	{
		if ( ! msg->IUSB2->USB2_Ifc_SetAlt( &reg->reg_Public, msg->Interface, bot->AlternateSetting ) )
		{
			goto bailout;
		}

		ifcdsc = bot;
	}

	msddev->msddev_RecoveryRequired = FALSE;
	msddev->msddev_Quirks = quirks;
	msddev->msddev_Protocol = ifcdsc->InterfaceProtocol;

	MSDDEBUG( "MSD: probing %04lX:%04lX interface %lu, subclass $%02lX, protocol $%02lX\n",
		(U32) msg->VendorID, (U32) msg->DeviceID, ifcnr,
		(U32) ifcdsc->InterfaceSubClass, (U32) ifcdsc->InterfaceProtocol );

	do_bulk_in	= TRUE;
	do_bulk_out	= TRUE;
	do_cbi = FALSE;

	switch( ifcdsc->InterfaceSubClass )
	{
		case /* 0x01 */ MSD_SubClass_RBC:
		case /* 0x02 */ MSD_SubClass_ATAPI:
		case /* 0x04 */ MSD_SubClass_UFI:
		case /* 0x05 */ MSD_SubClass_SFF:
		case /* 0x06 */ MSD_SubClass_SCSI:
		{
			switch( ifcdsc->InterfaceProtocol )
			{
				case MSD_Protocol_CBINT:
				case MSD_Protocol_CB:
				{
					if ( ( ifcdsc->InterfaceSubClass != MSD_SubClass_UFI ) ||
						( reg->reg_Function->fkt_Speed != USBSPEED_Full ) || ( ! msddev->msddev_Res_Control ) )
					{
						goto bailout;
					}

					do_cbi = ifcdsc->InterfaceProtocol == MSD_Protocol_CBINT;
					break;
				}

				case /* 0x50 */ MSD_Protocol_Bulk:
				{
					do_bulk_in	= TRUE;
					do_bulk_out	= TRUE;
					break;
				}

				default:
				{
					USBERROR( "MSD : MSD_Device_Alloc : Unsupported MSD Protocol (%ld)", ifcdsc->InterfaceProtocol );
					goto bailout;
				}
			}
			break;
		}

		default:
		{
			USBERROR( "MSD : MSD_Device_Alloc : Unsupported MSD Subclass (%ld)", ifcdsc->InterfaceSubClass );
			goto bailout;
		}
	}

	// ---

	if ( do_bulk_in )
	{
		msddev->msddev_Res_Bulk_In = ENDPOINTRES_OBTAINTAGS( reg,
			USB2Tag_EPRes_InterfaceNr, ifcnr,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
			USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
			TAG_END
		);

		if ( ! msddev->msddev_Res_Bulk_In )
		{
			USBERROR( "MSD : MSD_Device_Alloc : Error obtaining EndPoint Resource" );
			goto bailout;
		}
	}

	if ( do_bulk_out )
	{
		msddev->msddev_Res_Bulk_Out = ENDPOINTRES_OBTAINTAGS( reg,
//			USB2Tag_EPRes_AddZeroPacket, TRUE,
			USB2Tag_EPRes_InterfaceNr, ifcnr,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_Out,
			USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
			TAG_END
		);

		if ( ! msddev->msddev_Res_Bulk_Out )
		{
			USBERROR( "MSD : MSD_Device_Alloc : Error obtaining EndPoint Resource" );
			goto bailout;
		}

//		struct RealRequest *ioreq = msddev->msddev_Res_Bulk_Out->IORequests[0];
//		USBERROR( "msddev_Res_Bulk_Out : AddZP %ld", ioreq->req_Public.io_AddZeroPackets );
	}

	// --

	if ( do_cbi )
	{
		msddev->msddev_Res_CBIStatus = ENDPOINTRES_OBTAINTAGS( reg,
			USB2Tag_EPRes_InterfaceNr, ifcnr,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
			USB2Tag_EPRes_EPType, EPATT_Type_Interrupt,
			TAG_END );

		if ( ! msddev->msddev_Res_CBIStatus )
		{
			USBERROR( "MSD : UFI CBI requires an interrupt IN endpoint" );

			goto bailout;
		}
	}

	if ( ( ifcdsc->InterfaceProtocol == MSD_Protocol_Bulk ) && ( ! ( msddev->msddev_Quirks & MSD_QUIRK_SINGLE_LUN ) ) )
	{
		USBERROR( "MSD : MSD_Device_Alloc : Retrieving MSD MaxLun" );

		MaxLun = MSD_Device_GetMaxLun( usbbase, msddev );
	}
	else
	{
		MaxLun = 0;
	}

#ifdef MSD_UAS
allocate_disks:
#endif
	USBERROR( "MSD : MSD_Device_Alloc : MSD MaxLuns %ld", MaxLun );

	for ( lun = 0; ( lun <= MaxLun ) && ( ! msddev->msddev_Detached ) &&
		( ! msddev->msddev_Register->reg_Function->fkt_Detach ); lun++ )
	{
#ifdef MSD_UAS
		if ( msddev->msddev_UASCommand )
		{
			if ( msddev->msddev_RecoveryRequired )
			{
				break;
			}

			if ( ! ( present[lun / 8] & ( 1U << ( lun % 8 ) ) ) )
			{
				continue;
			}
		}
#endif
		msddisk = MSD_Disk_Alloc( usbbase, msddev, lun );

		if ( ! msddisk )
		{
			MSDDEBUG( "MSD: LUN %lu could not be initialized\n", lun );
			continue;
		}

		NODE_ADDTAIL( & msddev->msddev_MSDDisk_Header, & msddisk->msddisk_Node );
	}

#ifdef MSD_UAS
	if ( ( msddev->msddev_UASCommand ) && ( ! msddev->msddev_Detached ) &&
		( ( msddev->msddev_RecoveryRequired ) || ( ! Header_Head( &msddev->msddev_MSDDisk_Header ) ) ) )
	{
		goto fallback_bot;
	}
#endif

	if ( ( ! Header_Head( &msddev->msddev_MSDDisk_Header ) ) || ( msddev->msddev_Detached ) ||
		( msddev->msddev_Register->reg_Function->fkt_Detach ) )
	{
		goto bailout;
	}

	for ( msddisk = Header_Head( &msddev->msddev_MSDDisk_Header ); msddisk; msddisk = next )
	{
		next = Node_Next( msddisk );

		if ( ! MSD_Disk_Publish( usbbase, msddisk ) )
		{
			NODE_REMNODE( &msddev->msddev_MSDDisk_Header, &msddisk->msddisk_Node );

			MSD_Disk_Free( usbbase, msddisk );
		}
	}

	if ( ! Header_Head( &msddev->msddev_MSDDisk_Header ) )
	{
		goto bailout;
	}

	for ( msddisk = Header_Head( &msddev->msddev_MSDDisk_Header ); msddisk; msddisk = Node_Next( msddisk ) )
	{
		MSD_Disk_Announce( usbbase, msddisk );
	}

	error = FALSE;

bailout:

	if (( msddev ) && ( error ))
	{
		MSD_Device_Free( usbbase, msddev );
		msddev = NULL;
	}

	TASK_NAME_LEAVE();
	return( msddev );
}

// --
