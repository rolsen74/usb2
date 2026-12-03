
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"

// --

SEC_CODE static U32
ReportLength( const U8 *data, U32 size )
{
	U32 index;
	U32 offset;

	if ( ( size < 9 ) || ( data[1] != DSCTYPE_HID ) ||
		( data[0] < 9 ) || ( data[0] > size ) || ( data[5] > ( data[0] - 6 ) / 3 ) )
	{
		return ( 0 );
	}

	for ( index = 0; index < data[5]; index++ )
	{
		offset = 6 + 3 * index;

		if ( data[offset] == DSCTYPE_HID_REPORT )
		{
			return ( data[offset + 1] | ( (U32) data[offset + 2] << 8 ) );
		}
	}

	return ( 0 );
}

// --

SEC_CODE static U32
CachedLength( const struct HIDData *hd, U32 ifcnr )
{
	const U8 *desc;

	U32 size;
	U32 length;
	U32 report;
	S32 selected;

	desc = (PTR) hd->StartMsg->ConfigDescriptors;
	size = hd->Register->reg_Function->fkt_Config_Desc_Size;
	selected = FALSE;

	while ( ( desc ) && ( size >= 2 ) )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( selected )
			{
				break;
			}

			selected = ( length >= 9 ) && ( desc[2] == ifcnr ) &&
				( desc[3] == hd->StartMsg->InterfaceDescriptor->AlternateSetting );
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_HID ) )
		{
			report = ReportLength( desc, length );

			if ( report )
			{
				return ( report );
			}
		}

		desc += length;
		size -= length;
	}

	return ( 0 );
}

// --

SEC_CODE static U32
ReadDescriptor( struct USBBase *usbbase, struct HIDData *hd, U32 ifcnr, U32 type, U8 *data, U32 length )
{
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *sd;

	U32 tries;
	U32 actual;
	U8 shorts;

	ioreq = hd->Res_Control->IORequests[0];
	sd = hd->Res_Control->SetupData;
	shorts = ioreq->io_AllowShortPackets;
	actual = 0;

	sd->RequestType = REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface;
	sd->RequestCode = REQCODE_Get_Descriptor;
	sd->Value = LE_SWAP16( type << 8 );
	sd->Index = LE_SWAP16( ifcnr );
	sd->Length = LE_SWAP16( length );

	ioreq->io_Command = CMD_READ;
	ioreq->io_Data = data;
	ioreq->io_Length = length;
	ioreq->io_SetupData = sd;
	ioreq->io_SetupLength = sizeof( *sd );
	ioreq->io_AllowShortPackets = type == DSCTYPE_HID;

	for ( tries = 0; tries < 3; tries++ )
	{
		IO_DO( ioreq );

		if ( ( ! ioreq->io_Error ) && ( ioreq->io_Actual <= length ) &&
			( ( type == DSCTYPE_HID ) || ( ioreq->io_Actual == length ) ) )
		{
			actual = ioreq->io_Actual;
			break;
		}

		if ( ioreq->io_Error == USB2Err_Device_Detached )
		{
			break;
		}
	}

	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;
	ioreq->io_AllowShortPackets = shorts;

	return ( actual );
}

// --

SEC_CODE static S32
ReadReport( struct USBBase *usbbase, struct HIDData *hd, U32 ifcnr, U32 length )
{
	if ( ! length )
	{
		return ( FALSE );
	}

	hd->ReportBuffer = MEM_ALLOCVEC( length, TRUE );

	if ( ! hd->ReportBuffer )
	{
		hd->AllocationFailed = TRUE;

		return ( FALSE );
	}

	if ( ReadDescriptor( usbbase, hd, ifcnr, DSCTYPE_HID_REPORT, hd->ReportBuffer, length ) == length )
	{
		hd->ReportSize = length;

		return ( TRUE );
	}

	MEM_FREEVEC( hd->ReportBuffer );

	hd->ReportBuffer = NULL;

	return ( FALSE );
}

// --

SEC_CODE S32
Report_Read_Report( struct USBBase *usbbase, struct HIDData *hd, U32 ifcnr )
{
	U8 data[255];
	U32 actual;
	U32 length;

	length = CachedLength( hd, ifcnr );

	if ( ReadReport( usbbase, hd, ifcnr, length ) )
	{
		return ( TRUE );
	}

	if ( hd->AllocationFailed )
	{
		return ( FALSE );
	}

	actual = ReadDescriptor( usbbase, hd, ifcnr, DSCTYPE_HID, data, sizeof( data ) );

	length = ReportLength( data, actual );

	return ( ReadReport( usbbase, hd, ifcnr, length ) );
}

// --
