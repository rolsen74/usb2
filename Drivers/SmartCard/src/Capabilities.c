
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/SmartCard.h"

// --

LONG
SmartCard_GetCapabilities( struct USB2SmartCardCapabilitiesIFace *Self, ULONG unit, ULONG instance,
	struct USB2SmartCardCapabilities *capabilities )
{
	struct SmartCardDriver *base;
	struct SmartCardReader *reader;

	LONG result;

	if ( ( unit >= USB2SMARTCARD_UNITS ) || ( ! instance ) || ( ! capabilities ) )
	{
		return ( USB2SC_BadArgument );
	}

	base = (PTR) Self->Data.LibBase;
	result = USB2SC_NoReader;

	IExec->ObtainSemaphore( &base->Lock );

	reader = base->Readers[unit];

	if ( ( reader ) && ( reader->Instance == instance ) )
	{
		*capabilities = reader->Capabilities;
		result = USB2SC_Okay;
	}

	IExec->ReleaseSemaphore( &base->Lock );

	return ( result );
}

// --

LONG
SmartCard_GetDescriptorInfo( struct USB2SmartCardReaderIFace *Self, ULONG unit, ULONG instance,
	struct USB2SmartCardDescriptorInfo *descriptor )
{
	struct SmartCardDriver *base;
	struct SmartCardReader *reader;

	LONG result;

	if ( ( unit >= USB2SMARTCARD_UNITS ) || ( ! instance ) || ( ! descriptor ) )
	{
		return ( USB2SC_BadArgument );
	}

	base = (PTR) Self->Data.LibBase;
	result = USB2SC_NoReader;

	IExec->ObtainSemaphore( &base->Lock );

	reader = base->Readers[unit];

	if ( ( reader ) && ( reader->Instance == instance ) )
	{
		*descriptor = reader->Descriptor;
		result = USB2SC_Okay;
	}

	IExec->ReleaseSemaphore( &base->Lock );

	return ( result );
}

// --

LONG
SmartCard_GetValues( struct USB2SmartCardCapabilitiesIFace *Self, ULONG unit, ULONG instance,
	enum USB2SmartCardValueList list, ULONG *values, ULONG capacity, ULONG *count )
{
	struct USB2SmartCardCapabilities capabilities;
	struct SmartCardDriver *base;
	struct SmartCardReader *reader;
	struct SmartCardCommand *command;
	struct MsgPort *port;

	ULONG required;
	ULONG bytes;
	LONG result;
	S32 queued;

	if ( ! count )
	{
		return ( USB2SC_BadArgument );
	}

	*count = 0;

	if ( ( ( list != USB2SC_ClockFrequencies ) && ( list != USB2SC_DataRates ) ) ||
		( ( capacity ) && ( ! values ) ) )
	{
		return ( USB2SC_BadArgument );
	}

	result = SmartCard_GetCapabilities( Self, unit, instance, &capabilities );

	if ( result != USB2SC_Okay )
	{
		return ( result );
	}

	required = list == USB2SC_ClockFrequencies ? capabilities.ClockCount : capabilities.RateCount;

	if ( capacity < required )
	{
		*count = required;

		return ( USB2SC_BufferTooSmall );
	}

	if ( ! required )
	{
		return ( USB2SC_Okay );
	}

	port = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( USB2SC_NoMemory );
	}

	bytes = required * sizeof( ULONG );

	command = IExec->AllocVecTags( sizeof( *command ) + bytes, AVT_Type, MEMF_SHARED, AVT_Clear, 0, TAG_END );

	if ( ! command )
	{
		IExec->FreeSysObject( ASOT_PORT, port );

		return ( USB2SC_NoMemory );
	}

	command->Message.mn_Length = sizeof( *command ) + bytes;
	command->Message.mn_ReplyPort = port;
	command->ValueList = list;
	command->ValueCount = required;
	command->Result = USB2SC_NoReader;
	base = (PTR) Self->Data.LibBase;
	queued = FALSE;

	IExec->ObtainSemaphore( &base->Lock );

	reader = base->Readers[unit];

	if ( ( reader ) && ( reader->Instance == instance ) )
	{
		IExec->PutMsg( reader->Commands, &command->Message );

		queued = TRUE;
	}

	IExec->ReleaseSemaphore( &base->Lock );

	if ( queued )
	{
		IExec->WaitPort( port );

		IExec->GetMsg( port );

		if ( command->Result == USB2SC_Okay )
		{
			IExec->CopyMem( command + 1, values, bytes );

			*count = required;
		}
	}

	result = command->Result;

	IExec->FreeVec( command );

	IExec->FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --

LONG
SmartCard_QueryValues( struct SmartCardReader *reader, struct SmartCardCommand *command )
{
	struct USB2_EPResource *control;
	struct USB2_IORequest *request;
	struct USB2_SetupData *setup;

	ULONG *values;
	U32 length;
	U32 actual;
	U32 start;
	U32 idx;
	S32 error;

	control = reader->Registration->Res_Control;
	request = control->IORequests[0];
	setup = control->SetupData;
	values = (PTR)( command + 1 );
	length = command->ValueCount * sizeof( ULONG );
	setup->RequestType = REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = command->ValueList;
	setup->Value = 0;
	setup->Index = LE_SWAP16( reader->Interface );
	setup->Length = LE_SWAP16( length );
	request->io_SetupData = setup;
	request->io_SetupLength = sizeof( *setup );

	start = SmartCard_Now( reader );

	error = SmartCard_Transfer( reader, control, CMD_READ, (U8 *) values, length,
		start, CCID_IO_US, CCID_IO_US, &actual );

	request->io_Data = NULL;

	if ( error )
	{
		return ( ( error == USB2Err_Device_Detached ) ? USB2SC_NoReader : USB2SC_USBError );
	}

	if ( actual != length )
	{
		return ( USB2SC_ProtocolError );
	}

	for ( idx = 0; idx < command->ValueCount; idx++ )
	{
		values[idx] = CCID_Read32( (const U8 *) &values[idx] );
	}

	return ( USB2SC_Okay );
}

// --
