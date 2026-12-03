
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define VC_GET_CUR 0x81
#define VC_GET_INFO 0x86
#define VC_SET_CUR 0x01
#define VC_REQUEST_ERROR 0x0200
#define VC_CONTROL_TIMEOUT 500000U

// --

SEC_CODE S32
Video_VC_Address( struct VideoUnit *unit, U8 entity )
{
	const U8 *data;
	const U8 *desc;
	U32 size;
	U32 offset;
	U32 length;
	U32 index;
	U32 total;
	S32 interface;
	S32 found;
	S32 matched;

	if ( unit->OV534 )
	{
		return ( -1 );
	}

	data = (PTR) unit->StartMsg->ConfigDescriptors;
	size = Video_LE16( data + 2 );
	interface = -1;
	found = -1;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( -1 );
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) )
		{
			interface = ( ( ! desc[3] ) && ( desc[5] == USBCLASS_Video ) && ( desc[6] == 1 ) ) ? desc[2] : -1;
		}
		else if ( ( interface >= 0 ) && ( desc[1] == 0x24 ) && ( length >= 12 ) &&
			( desc[2] == 1 ) && ( desc[11] == length - 12 ) )
		{
			matched = FALSE;

			for ( index = 12; index < length; index++ )
			{
				matched |= desc[index] == unit->InterfaceNr;
			}

			if ( matched )
			{
				if ( found >= 0 )
				{
					return ( -1 );
				}

				total = Video_LE16( desc + 5 );

				if ( ( total < length ) || ( total > size - offset ) )
				{
					return ( -1 );
				}

				matched = ! entity;

				for ( index = length; index < total; index += desc[index] )
				{
					if ( ( desc[index] < 4 ) || ( desc[index] > total - index ) || ( desc[index + 1] != 0x24 ) )
					{
						return ( -1 );
					}

					if ( ( entity ) && ( desc[index + 2] >= 2 ) && ( desc[index + 2] <= 7 ) && ( desc[index + 3] == entity ) )
					{
						if ( matched )
						{
							return ( -1 );
						}

						matched = TRUE;
					}
				}

				if ( ! matched )
				{
					return ( -1 );
				}

				found = interface;
			}

			interface = -1;
		}
	}

	return ( found );
}

// --

enum VCStage
{
	VC_CAPABILITIES,
	VC_TRANSFER,
	VC_DEVICE_ERROR
};

// --

static void
Submit( struct VideoUnit *unit, U8 type, U8 code, U16 value, U16 index, U8 *data, U8 length )
{
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	io = unit->VCResource->IORequests[0];
	setup = unit->VCResource->SetupData;
	setup->RequestType = type;
	setup->RequestCode = code;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );
	io->io_Command = ( type & REQTYPE_Read ) ? CMD_READ : CMD_WRITE;
	io->io_Data = data;
	io->io_Length = length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_TimeOut = VC_CONTROL_TIMEOUT;

	SendIO( (PTR) io );
}

// --

static void
SubmitTransfer( struct VideoUnit *unit )
{
	struct VideoControlRequest *control;

	U8 type;
	U16 index;

	control = unit->VCWork;
	type = REQTYPE_Class | REQTYPE_Interface;
	index = ( (U16) control->Entity << 8 ) | unit->VCNumber;

	if ( control->Request != VC_SET_CUR )
	{
		type |= REQTYPE_Read;
	}

	unit->VCStage = VC_TRANSFER;

	Submit( unit, type, control->Request, (U16) control->Selector << 8, index, control->Data, control->Length );
}

// --

SEC_CODE S8
Video_VC_Control( struct VideoUnit *unit, struct IOStdReq *request )
{
	struct VideoControlRequest *control;
	struct USB2_Interface *interface;
	struct USB2_EPResource *resource;

	S32 number;
	S32 claimed;

	if ( unit->USBDetached )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( ( unit->VCRequest ) || ( unit->StreamErrorResource ) )
	{
		return ( IOERR_UNITBUSY );
	}

	claimed = FALSE;
	interface = NULL;

	if ( request->io_Command == VIDEO_CMD_TRIGGER_STILL )
	{
		if ( ! Video_Still_Ready( unit ) )
		{
			return ( IOERR_UNITBUSY );
		}

		control = &unit->StillControl;
		control->Entity = 0;
		control->Selector = 5;
		control->Request = VC_SET_CUR;
		control->Length = 1;
		control->Data[0] = 1;
		number = unit->InterfaceNr;
	}
	else
	{
		control = request->io_Data;

		if ( ( ! control ) || ( request->io_Length < sizeof( *control ) ) ||
			( ! control->Selector ) || ( ! control->Length ) || ( control->Length > sizeof( control->Data ) ) )
		{
			return ( IOERR_BADLENGTH );
		}

		if ( ( control->Request != VC_SET_CUR ) && ( ( control->Request < VC_GET_CUR ) || ( control->Request > 0x87 ) ) )
		{
			return ( IOERR_NOCMD );
		}

		number = Video_VC_Address( unit, control->Entity );

		if ( number < 0 )
		{
			return ( IOERR_NOCMD );
		}

		interface = unit->StatusInterface;

		if ( ! interface )
		{
			interface = USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &unit->Register->FKT_ID,
				USB2Tag_Find_InterfaceNumber, number, TAG_END );

			if ( ( ! interface ) || ( ! USB2_Ifc_Claim( unit->Register, interface ) ) )
			{
				return ( IOERR_UNITBUSY );
			}

			claimed = TRUE;
		}
	}

	resource = USB2_EPRes_ObtainTags( unit->Register, USB2Tag_EPRes_EPType, EPATT_Type_Control,
		USB2Tag_EPRes_MsgPort, unit->StreamPort, TAG_END );

	if ( ! resource )
	{
		if ( claimed )
		{
			USB2_Ifc_Declaim( unit->Register, interface );
		}

		return ( IOERR_OPENFAIL );
	}

	ObtainSemaphore( &unit->Base->Semaphore );

	if ( request->io_Flags & VIDEO_IO_ABORT )
	{
		ReleaseSemaphore( &unit->Base->Semaphore );

		USB2_EPRes_Release( resource );

		if ( claimed )
		{
			USB2_Ifc_Declaim( unit->Register, interface );
		}

		return ( IOERR_ABORTED );
	}

	unit->VCInterface = interface;
	unit->VCClaimed = claimed;
	unit->VCResource = resource;
	unit->VCRequest = request;
	unit->VCWork = control;
	unit->VCNumber = number;
	control->RequestError = VIDEO_CONTROL_ERROR_UNKNOWN;

	if ( control->Request == VC_SET_CUR )
	{
		unit->VCStage = VC_CAPABILITIES;

		Submit( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, VC_GET_INFO,
			(U16) control->Selector << 8, ( (U16) control->Entity << 8 ) | number, &unit->VCInfo, 1 );
	}
	else
	{
		SubmitTransfer( unit );
	}

	ReleaseSemaphore( &unit->Base->Semaphore );

	return ( 0 );
}

// --

SEC_CODE void
Video_VC_Done( struct VideoUnit *unit, S32 cancel )
{
	struct IOStdReq *request;
	struct VideoControlRequest *control;
	struct USB2_IORequest *io;

	S8 error;

	request = unit->VCRequest;

	if ( ! request )
	{
		return;
	}

	io = unit->VCResource->IORequests[0];

	if ( ! CheckIO( (PTR) io ) )
	{
		if ( ! cancel )
		{
			return;
		}

		AbortIO( (PTR) io );
	}

	error = WaitIO( (PTR) io );
	control = unit->VCWork;
	unit->USBDetached |= error == USB2Err_Device_Detached;

	if ( ( ! error ) && ( io->io_Actual != io->io_Length ) )
	{
		error = USB2Err_Host_RuntPacket;
	}

	ObtainSemaphore( &unit->Base->Semaphore );

	if ( ( ! cancel ) && ( ! unit->USBDetached ) && ( ! ( request->io_Flags & VIDEO_IO_ABORT ) ) )
	{
		if ( unit->VCStage == VC_DEVICE_ERROR )
		{
			if ( ! error )
			{
				control->RequestError = unit->VCInfo;
			}

			error = USB2Err_Host_Stall;
		}
		else if ( ( error == USB2Err_Host_Stall ) && ( request->io_Command != VIDEO_CMD_TRIGGER_STILL ) )
		{
			unit->VCStage = VC_DEVICE_ERROR;

			Submit( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, VC_GET_CUR,
				VC_REQUEST_ERROR, unit->VCNumber, &unit->VCInfo, 1 );

			ReleaseSemaphore( &unit->Base->Semaphore );

			return;
		}
		else if ( ( ! error ) && ( unit->VCStage == VC_CAPABILITIES ) )
		{
			if ( ( unit->VCInfo & 2 ) && ( ! ( unit->VCInfo & ( 4 | 0x10 ) ) ) )
			{
				SubmitTransfer( unit );

				ReleaseSemaphore( &unit->Base->Semaphore );

				return;
			}

			error = IOERR_NOCMD;
		}
	}

	ReleaseSemaphore( &unit->Base->Semaphore );

	USB2_EPRes_Release( unit->VCResource );

	if ( unit->VCClaimed )
	{
		USB2_Ifc_Declaim( unit->Register, unit->VCInterface );
	}

	unit->VCResource = NULL;
	unit->VCInterface = NULL;
	unit->VCClaimed = FALSE;

	ObtainSemaphore( &unit->Base->Semaphore );

	if ( unit->USBDetached )
	{
		error = USB2Err_Device_Detached;
	}
	else if ( ( cancel ) || ( request->io_Flags & VIDEO_IO_ABORT ) )
	{
		error = IOERR_ABORTED;
	}

	if ( ! error )
	{
		request->io_Actual = ( request->io_Command == VIDEO_CMD_TRIGGER_STILL ) ? 0 : control->Length;
		control->RequestError = 0;
	}

	unit->VCRequest = NULL;
	request->io_Error = error;

	ReplyMsg( (PTR) request );

	ReleaseSemaphore( &unit->Base->Semaphore );

	if ( unit->StreamErrorDeferred )
	{
		unit->StreamErrorDeferred = FALSE;

		if ( ( unit->Stream ) && ( ! unit->USBDetached ) && ( ! Video_Stream_Error( unit ) ) && ( unit->BulkHalted ) )
		{
			unit->BulkHalted = FALSE;

			Video_Read_Reply( unit, USB2Err_Host_Stall );
		}
	}
}

// --
