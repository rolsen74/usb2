
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

S32
TMC_Control( struct TMCDevice *device, U8 type, U8 request, U16 value, U16 index,
	U8 *reply, U16 size, U32 timeout )
{
	struct USB2_EPResource *control;
	struct USB2_SetupData *setup;
	struct USB2_IORequest *io;

	S32 error;

	control = device->Reg->Res_Control;
	setup = control->SetupData;
	io = control->IORequests[0];
	setup->RequestType = REQTYPE_Read | type;
	setup->RequestCode = request;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( size );
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_Command = CMD_READ;
	io->io_Data = reply;
	io->io_Length = size;
	io->io_AllowShortPackets = FALSE;
	io->io_TimeOut = timeout;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error )
	{
		return ( error );
	}

	if ( io->io_Actual != size )
	{
		return ( -1 );
	}

	return ( reply[0] );
}

// --

BOOL
TMC_Identify( struct TMCDevice *device )
{
	U8 reply[1];
	S32 status;

	if ( ! ( device->InterfaceCaps & TMC_CAN_IDENTIFY ) )
	{
		FPrintf( ErrorOutput(), "The instrument does not support indicator pulse.\n" );

		return ( FALSE );
	}

	status = TMC_Control( device, TMC_INTERFACE, TMC_INDICATOR_PULSE, 0, device->Interface, reply, sizeof( reply ), TMC_TIMEOUT );

	if ( status != TMC_STATUS_SUCCESS )
	{
		FPrintf( ErrorOutput(), "USBTMC INDICATOR_PULSE failed (status %ld).\n", status );

		return ( FALSE );
	}

	return ( TRUE );
}

// --
