
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static S32
FindEndpoints( struct PrinterUnit *unit, struct USB2_DriverMessage *msg, U8 *alternate )
{
	const U8 *config;
	const U8 *desc;
	const U8 *end;
	const U8 *candidate;

	U32 size;
	U32 rank;
	U32 best;
	U8 input;
	U8 output;

	config = (PTR)msg->ConfigDescriptors;
	size = 0;

	if ( ( ! config ) || ( ! msg->Function ) ||
		( USB2_Attr_Get( msg->Function->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) ) ||
		( size < 9 ) || ( config[0] < 9 ) || ( config[1] != DSCTYPE_Configuration ) ||
		( size != ( (U32) config[2] | ( (U32) config[3] << 8 ) ) ) )
	{
		return ( FALSE );
	}

	end = config + size;
	candidate = NULL;
	input = 0;
	output = 0;
	best = 0;

	for ( desc = config; ; desc += desc[0] )
	{
		if ( ( desc < end ) && ( ( end - desc < 2 ) || ( desc[0] < 2 ) || ( desc[0] > end - desc ) ) )
		{
			return ( FALSE );
		}

		if ( ( desc == end ) || ( desc[1] == DSCTYPE_Interface ) )
		{
			if ( ( candidate ) && ( output ) &&
				( ( candidate[7] == USBPRT_PROTOCOL_UNIDIRECTIONAL ) || ( input ) ) )
			{
				rank = candidate[3] == msg->InterfaceDescriptor->AlternateSetting ? 4 : 1;

				if ( ( rank == 1 ) && ( candidate[7] == USBPRT_PROTOCOL_BIDIRECTIONAL ) )
				{
					rank = 3;
				}
				else if ( ( rank == 1 ) && ( candidate[7] == USBPRT_PROTOCOL_IEEE1284_4 ) )
				{
					rank = 2;
				}

				if ( rank > best )
				{
					best = rank;
					*alternate = candidate[3];
					unit->unit_Protocol = candidate[7];
					unit->unit_Dot4_OutAddress = output;
					unit->unit_Dot4_InAddress = unit->unit_Protocol == USBPRT_PROTOCOL_UNIDIRECTIONAL ? 0 : input;
				}
			}

			if ( desc == end )
			{
				break;
			}

			candidate = NULL;
			input = 0;
			output = 0;

			if ( ( desc[0] >= 9 ) && ( desc[2] == msg->InterfaceDescriptor->InterfaceNumber ) &&
				( desc[5] == USBCLASS_Printer ) && ( desc[6] == USBPRT_SUBCLASS_Printer ) &&
				( desc[7] >= USBPRT_PROTOCOL_UNIDIRECTIONAL ) && ( desc[7] <= USBPRT_PROTOCOL_IEEE1284_4 ) )
			{
				candidate = desc;
			}
		}
		else if ( ( candidate ) && ( desc[1] == DSCTYPE_EndPoint ) && ( desc[0] >= 7 ) &&
			( ( desc[3] & 3 ) == EPATT_Type_Bulk ) && ( EPADR_Dir_Number( desc[2] ) ) )
		{
			if ( desc[2] & EPADR_Dir_Mask )
			{
				if ( ! input )
				{
					input = desc[2];
				}
			}
			else if ( ! output )
			{
				output = desc[2];
			}
		}
	}

	return ( best != 0 );
}

// --

S32
Process_Setup_Device( struct PrinterUnit *unit, struct USB2_DriverMessage *msg )
{
	struct USB2_EPResource *control;
	struct USB2_IORequest *usbio;

	S32 retval;
	U32 cnt;
	U8 alternate;

	retval = FALSE;

	USBERROR( "Printer : __myProcess_Setup_Device" );

	alternate = msg->InterfaceDescriptor->AlternateSetting;
	unit->unit_OriginalAlternate = alternate;

	if ( ! FindEndpoints( unit, msg, &alternate ) )
	{
		goto bailout;
	}

	unit->unit_USB_Register = USB2_Reg_RegisterTags(
		USB2Tag_Reg_DriverMessage, msg,
		USB2Tag_Reg_Title, "Printer",
		TAG_END
	);

	if ( ! unit->unit_USB_Register )
	{
		USBERROR( "Printer : Failed to Register Device : Ifc %p", unit->unit_USB_Interface );

		goto bailout;
	}

	if ( alternate != unit->unit_OriginalAlternate )
	{
		if ( ! USB2_Ifc_SetAlt( unit->unit_USB_Register, unit->unit_USB_Interface, alternate ) )
		{
			goto bailout;
		}

		unit->unit_ChangedAlternate = TRUE;
	}

	unit->unit_Dot4_Active = unit->unit_Protocol == USBPRT_PROTOCOL_IEEE1284_4;
	control = unit->unit_USB_Register->Res_Control;
	usbio = control->IORequests[0];
	usbio->io_SetupData = control->SetupData;
	usbio->io_SetupLength = sizeof( *control->SetupData );

	unit->unit_Bulk_Tx_Resource = USB2_EPRes_ObtainTags( unit->unit_USB_Register,
		USB2Tag_EPRes_InterfaceNr, unit->unit_USB_Interface->IFC_Num,
		USB2Tag_EPRes_NrOfIORequest, NR_of_TXs,
		USB2Tag_EPRes_EPDirection, EPADR_Dir_Out,
		USB2Tag_EPRes_EndPointNr, unit->unit_Dot4_OutAddress,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
		USB2Tag_EPRes_TimeOut, PRINTER_TX_TIMEOUT_US,
//		USB2Tag_BufferSize, 1522,
		TAG_END
	);

	if ( ! unit->unit_Bulk_Tx_Resource )
	{
		USBERROR( "Printer : Error obtaining EndPoint Resource" );

		goto bailout;
	}

	if ( unit->unit_Dot4_InAddress )
	{
		unit->unit_Bulk_Rx_Resource = USB2_EPRes_ObtainTags( unit->unit_USB_Register,
			USB2Tag_EPRes_InterfaceNr, unit->unit_USB_Interface->IFC_Num,
			USB2Tag_EPRes_NrOfIORequest, 1,
			USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
			USB2Tag_EPRes_EndPointNr, unit->unit_Dot4_InAddress,
			USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
			USB2Tag_EPRes_TimeOut, 2000000,
			TAG_END
		);

		if ( ! unit->unit_Bulk_Rx_Resource )
		{
			goto bailout;
		}
	}

	for( cnt=0 ; cnt<NR_of_TXs ; cnt++ )
	{
		usbio = unit->unit_Bulk_Tx_Resource->IORequests[cnt];
		usbio->io_UserValue = cnt;

		if ( ! unit->unit_Dot4_Active )
		{
			AddTail( unit->unit_USB_IOReq_FreeList, (PTR) usbio );
		}
	}

	retval = TRUE;

bailout:

	return ( retval );
}
