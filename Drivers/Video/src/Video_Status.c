
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U32
StatusTransferSize( struct VideoUnit *unit, U8 number )
{
	const U8 *desc;
	U32 remaining;
	U32 length;
	S32 selected;
	S32 interrupt;

	desc = (PTR) unit->StartMsg->ConfigDescriptors;
	remaining = Video_LE16( desc + 2 );
	selected = FALSE;
	interrupt = FALSE;

	while( remaining >= 2 )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == number ) && ( ! desc[3] );
			interrupt = FALSE;
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) )
		{
			interrupt = ( length >= 7 ) && ( desc[2] & EPADR_Dir_Mask ) &&
				( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Interrupt );
		}
		else if ( ( interrupt ) && ( desc[1] == 0x25 ) && ( length == 5 ) && ( desc[2] == 3 ) )
		{
			return ( Video_LE16( desc + 3 ) );
		}

		desc += length;
		remaining -= length;
	}

	return ( 0 );
}

// --

SEC_CODE S8
Video_Status_Start( struct VideoUnit *unit, struct IOStdReq *request )
{
	struct USB2_Interface *interface;
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	S32 number;
	U32 length;

	if ( unit->USBDetached )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( ( unit->StatusRequest ) || ( unit->VCRequest ) )
	{
		return ( IOERR_UNITBUSY );
	}

	if ( ( ! request->io_Data ) || ( ! request->io_Length ) )
	{
		return ( IOERR_BADLENGTH );
	}

	number = Video_VC_Address( unit, 0 );

	if ( number < 0 )
	{
		return ( IOERR_NOCMD );
	}

	length = StatusTransferSize( unit, number );

	if ( ( length < 3 ) || ( length > sizeof( unit->StatusData ) ) )
	{
		return ( IOERR_NOCMD );
	}

	if ( request->io_Length < length )
	{
		return ( IOERR_BADLENGTH );
	}

	interface = USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &unit->Register->FKT_ID,
		USB2Tag_Find_InterfaceNumber, number, TAG_END );

	if ( ( ! interface ) || ( ! USB2_Ifc_Claim( unit->Register, interface ) ) )
	{
		return ( IOERR_UNITBUSY );
	}

	resource = USB2_EPRes_ObtainTags( unit->Register, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_MsgPort, unit->StreamPort, TAG_END );

	if ( ! resource )
	{
		USB2_Ifc_Declaim( unit->Register, interface );

		return ( IOERR_NOCMD );
	}

	unit->StatusInterface = interface;
	unit->Status = resource;
	unit->StatusRequest = request;
	io = resource->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = unit->StatusData;
	io->io_Length = length;
	io->io_AllowShortPackets = TRUE;

	SendIO( (PTR) io );

	return ( 0 );
}

// --

SEC_CODE void
Video_Status_Done( struct VideoUnit *unit, S8 cancel )
{
	struct IOStdReq *request;
	struct USB2_IORequest *io;

	S8 result;

	request = unit->StatusRequest;

	if ( ! request )
	{
		return;
	}

	io = unit->Status->IORequests[0];

	if ( ! CheckIO( (PTR) io ) )
	{
		if ( ! cancel )
		{
			return;
		}

		AbortIO( (PTR) io );
	}

	result = WaitIO( (PTR) io );

	ObtainSemaphore( &unit->Base->Semaphore );

	if ( ( unit->USBDetached ) || ( result == USB2Err_Device_Detached ) )
	{
		unit->USBDetached = TRUE;
		result = USB2Err_Device_Detached;
	}
	else if ( ( cancel ) || ( request->io_Flags & VIDEO_IO_ABORT ) )
	{
		result = IOERR_ABORTED;
	}
	else if ( ( ! result ) && ( ( io->io_Actual < 3 ) || ( io->io_Actual > io->io_Length ) ||
		( io->io_Actual > request->io_Length ) ||
		( ( unit->StatusData[0] == 1 ) && ( ( io->io_Actual < 6 ) || ( unit->StatusData[2] ) ||
			( unit->StatusData[4] > 4 ) ) ) ||
		( ( unit->StatusData[0] == 2 ) && ( ! unit->StatusData[2] ) &&
			( ( io->io_Actual != 4 ) || ( unit->StatusData[3] > 1 ) ) ) ||
		( ( unit->StatusData[0] != 1 ) && ( unit->StatusData[0] != 2 ) ) ) )
	{
		result = IOERR_BADLENGTH;
	}

	if ( ! result )
	{
		CopyMem( unit->StatusData, request->io_Data, io->io_Actual );

		request->io_Actual = io->io_Actual;
	}

	request->io_Error = result;
	unit->StatusRequest = NULL;

	ReleaseSemaphore( &unit->Base->Semaphore );

	USB2_EPRes_Release( unit->Status );

	if ( unit->VCInterface == unit->StatusInterface )
	{
		unit->VCClaimed = TRUE;
	}
	else
	{
		USB2_Ifc_Declaim( unit->Register, unit->StatusInterface );
	}

	unit->Status = NULL;
	unit->StatusInterface = NULL;

	if ( ( ! result ) && ( unit->Stream ) && ( unit->StatusData[0] == 2 ) &&
		( unit->StatusData[1] == unit->InterfaceNr ) && ( unit->StatusData[2] ) )
	{
		Video_Stream_Error( unit );
	}

	ReplyMsg( (PTR) request );
}

// --
