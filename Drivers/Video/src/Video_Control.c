/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Video_Control_Index( struct VideoUnit *unit, U8 type, U8 code, U16 value, U16 index,
	PTR data, U16 length, U32 timeout )
{
struct USB2_IORequest *ioreq;
struct USB2_SetupData *setup;
struct TimeVal time;

U64 now;

	ioreq = unit->Control->IORequests[0];

	if ( unit->USBDetached )
	{
		ioreq->io_Error = USB2Err_Device_Detached;
		ioreq->io_Actual = 0;

		return ( FALSE );
	}

	setup = unit->Control->SetupData;
	setup->RequestType = type;
	setup->RequestCode = code;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );

	ioreq->io_Command = ( type & REQTYPE_Read ) ? CMD_READ : CMD_WRITE;
	ioreq->io_Data = data;
	ioreq->io_Length = length;
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( struct USB2_SetupData );
	ioreq->io_TimeOut = timeout;

	if ( unit->ProbeClock )
	{
		unit->ProbeClock->GetUpTime( & time );

		now = (U64) time.Seconds * 1000000 + time.Microseconds;

		if ( now >= unit->ProbeDeadline )
		{
			ioreq->io_Error = USB2Err_Host_Timeout;

			return ( FALSE );
		}

		if ( ( ! timeout ) || ( unit->ProbeDeadline - now < timeout ) )
		{
			ioreq->io_TimeOut = unit->ProbeDeadline - now;
		}
	}

	DoIO( (PTR) ioreq );

	if ( ioreq->io_Error == USB2Err_Device_Detached )
	{
		unit->USBDetached = TRUE;
	}

	return ( ( ioreq->io_Error == USB2Err_NoError ) && ( ioreq->io_Actual == length ) );
}

// --

SEC_CODE S32
Video_Control( struct VideoUnit *unit, U8 type, U8 code, U16 value, PTR data, U16 length )
{
	return ( Video_Control_Index( unit, type, code, value, unit->InterfaceNr, data, length, 0 ) );
}

// --

SEC_CODE S32
Video_Stream_Error( struct VideoUnit *unit )
{
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	if ( unit->VCRequest )
	{
		unit->StreamErrorDeferred = TRUE;

		return ( TRUE );
	}

	if ( unit->StreamErrorResource )
	{
		return ( TRUE );
	}

	unit->StreamErrorResource = USB2_EPRes_ObtainTags( unit->Register, USB2Tag_EPRes_EPType, EPATT_Type_Control,
		USB2Tag_EPRes_MsgPort, unit->StreamPort, TAG_END );

	if ( ! unit->StreamErrorResource )
	{
		return ( FALSE );
	}

	io = unit->StreamErrorResource->IORequests[0];
	setup = unit->StreamErrorResource->SetupData;
	setup->RequestType = REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = 0x81;
	setup->Value = LE_SWAP16( 0x0600 );
	setup->Index = LE_SWAP16( unit->InterfaceNr );
	setup->Length = LE_SWAP16( 1 );
	io->io_Command = CMD_READ;
	io->io_Data = &unit->StreamErrorReply;
	io->io_Length = 1;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_TimeOut = 100000;

	SendIO( (PTR) io );

	return ( TRUE );
}

// --

SEC_CODE void
Video_Stream_Error_Done( struct VideoUnit *unit, S32 cancel )
{
	struct USB2_IORequest *io;

	S8 error;
	S32 valid;
	U8 probe[sizeof( unit->Commit )];

	if ( ! unit->StreamErrorResource )
	{
		return;
	}

	io = unit->StreamErrorResource->IORequests[0];

	if ( ! CheckIO( (PTR) io ) )
	{
		if ( ! cancel )
		{
			return;
		}

		AbortIO( (PTR) io );
	}

	error = WaitIO( (PTR) io );

	unit->USBDetached |= error == USB2Err_Device_Detached;
	valid = ( ! error ) && ( io->io_Actual == 1 );

	USB2_EPRes_Release( unit->StreamErrorResource );

	unit->StreamErrorResource = NULL;

	if ( cancel )
	{
		unit->BulkHalted = FALSE;

		return;
	}

	if ( valid )
	{
		unit->StreamError = unit->StreamErrorReply;
	}

	if ( ( valid ) && ( unit->StreamError == 6 ) )
	{
		unit->FormatChange.FormatIndex = 0;

		if ( Video_Control_Index( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			0x81, 0x0100, unit->InterfaceNr, probe, unit->ProbeLength, 100000 ) )
		{
			unit->FormatChange.FormatIndex = probe[2];
			unit->FormatChange.FrameIndex = probe[3];
			unit->FormatChange.FrameInterval = Video_LE32( probe + 4 );
			unit->FormatChange.MaxFrameSize = Video_LE32( probe + 18 );
			unit->FormatChange.MaxPayloadSize = Video_LE32( probe + 22 );
		}

		unit->Control->IORequests[0]->io_Data = NULL;

		if ( ( unit->BulkHalted ) && ( unit->Stream ) )
		{
			USB2_EPRes_Destall( unit->Stream );
		}

		Video_Stream_Close( unit );

		unit->StreamConfigured = FALSE;

		Video_Read_Reply( unit, VIDEO_ERR_FORMAT_CHANGED );
	}
	else if ( unit->BulkHalted )
	{
		unit->BulkHalted = FALSE;

		if ( ( unit->Stream ) && ( USB2_EPRes_Destall( unit->Stream ) ) )
		{
			Video_Read_Start( unit );
		}
		else
		{
			Video_Read_Reply( unit, USB2Err_Host_Stall );
		}
	}
}

// --

SEC_CODE S32
Video_Stream_SetAlt( struct VideoUnit *unit, U32 alt )
{
	if ( USB2_Ifc_SetAlt( unit->Register, unit->StartMsg->Interface, alt ) )
	{
		return ( TRUE );
	}

	DebugPrintF( "USB Video: %04lx:%04lx unit %lu could not select alternate %lu\n",
		unit->Format.VendorID, unit->Format.DeviceID, unit->UnitNr, alt );

	return ( FALSE );
}

// --
